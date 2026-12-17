#include "bigmem.h"
#include "torbox.h"
#include "dl.h"
#include "fs.h"
#include "http.h"
#include "log.h"
#include "settings.h"
#include "util.h"

#include <ctype.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

/* TorBox downloads the torrent, or the file of a site's link, on its servers; the files then come from
 * TorBox over HTTPS, with the usual engine. Only api.torbox.app and the file links it gives are asked, with the user's key. */

#define TB_API      "https://api.torbox.app/v1/api"
/* TorBox asks download managers for "4 or less" connections; the user picks (maintainer, 5 Dec) */
#define TB_CONNS    4
#define MAX_JOBS    16
#define MAGNET_MAX  4096
#define POLL_MS     5000
#define RETRY_MS    10000
#define MAX_TRIES   3            /* times a new torrent is sent when TorBox does not answer */
#define ANSWER_MAX  (256 * 1024) /* the list of a torrent with its files */
#define SMALL_MAX   (16 * 1024)
#define BOUNDARY    "ps4dm-torbox-form"

enum { J_ADDING, J_WAITING, J_CHOOSE, J_FAILED };
static const char *const k_state[] = { "adding", "waiting", "choose", "failed" };

/* "extract and install when done", carried to the downloads the job makes */
typedef struct {
    int on, del;
    char pw[256];                /* the archive's password: kept in memory only, as the downloads do */
} after_t;

typedef struct {
    int used, id, state, torrent_id, tries, conns;
    after_t after;
    int web;                     /* a site's link (TorBox's web downloads), not a magnet link */
    char hash[64], name[256], dir[FS_PATH_MAX], link[MAGNET_MAX], error[192];
    double progress;
    long long size, speed, next;
    tb_file_t file[TB_MAX_FILES];
    int nfile;
} job_t;

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static job_t g_job[MAX_JOBS];
static int g_next_id = 1;
static char g_file[FS_PATH_MAX + 16];
static volatile int g_running;
static pthread_t g_thread;
static int g_insecure;           /* TorBox's certificate was not trusted once: it is no longer checked */

/* ---------- reading TorBox's answers ---------- */

static const char *object_of(const char *json)
{
    return json ? strchr(json, '{') : NULL;
}

int tb_parse_answer(const char *json, int status, const char **data, char *err, size_t errn)
{
    char code[64] = "", detail[160] = "";
    const char *obj = object_of(json);
    *data = NULL;
    if (obj && json_bool(obj, "success", 0) && status >= 200 && status < 300) {
        *data = json_get(obj, "data");
        return 1;
    }
    if (obj) {
        json_str(obj, "error", code, sizeof(code));
        json_str(obj, "detail", detail, sizeof(detail));
    }
    if (detail[0] && code[0]) snprintf(err, errn, "TorBox: %s (%s)", detail, code);
    else if (detail[0] || code[0]) snprintf(err, errn, "TorBox: %s", detail[0] ? detail : code);
    else snprintf(err, errn, "TorBox answered HTTP %d", status);
    return 0;
}

int tb_parse_created(const char *json, int status, int *torrent_id, char *hash, size_t hn, char *err, size_t errn)
{
    const char *data;
    *torrent_id = 0;
    hash[0] = 0;
    if (!tb_parse_answer(json, status, &data, err, errn)) return 0;
    if (data && *data == '{') {
        *torrent_id = (int)json_num(data, "torrent_id", 0);
        if (*torrent_id <= 0) *torrent_id = (int)json_num(data, "webdownload_id", 0);
        json_str(data, "hash", hash, hn);
    }
    if (*torrent_id <= 0 && !hash[0]) {
        snprintf(err, errn, "TorBox did not say which torrent it is");
        return 0;
    }
    return 1;
}

static double number_of(const char *obj, const char *key)
{
    const char *p = json_get(obj, key);
    return p ? strtod(p, NULL) : 0;
}

int tb_parse_torrent(const char *obj, tb_torrent_t *t)
{
    const char *p, *item;
    memset(t, 0, sizeof(*t));
    if (!obj || *obj != '{') return 0;
    t->id = (int)json_num(obj, "id", 0);
    json_str(obj, "hash", t->hash, sizeof(t->hash));
    json_str(obj, "name", t->name, sizeof(t->name));
    json_str(obj, "download_state", t->state, sizeof(t->state));
    json_str(obj, "error", t->error, sizeof(t->error));
    t->progress = number_of(obj, "progress");
    t->size = json_num(obj, "size", 0);
    t->speed = json_num(obj, "download_speed", 0);
    t->finished = json_bool(obj, "download_finished", 0);
    t->present = json_bool(obj, "download_present", 0);
    /* files is null until the download has finished */
    p = json_get(obj, "files");
    if (p && *p != '[') p = NULL;
    while (p && t->nfile < TB_MAX_FILES && (p = json_next(p, &item)) != NULL) {
        tb_file_t *f = &t->file[t->nfile];
        char name[512];
        if (*item != '{') continue;
        f->id = (int)json_num(item, "id", -1);
        f->size = json_num(item, "size", 0);
        if (!json_str(item, "short_name", name, sizeof(name)) || !name[0]) json_str(item, "name", name, sizeof(name));
        const char *slash = strrchr(name, '/');
        snprintf(f->name, sizeof(f->name), "%s", slash ? slash + 1 : name);
        if (f->id >= 0 && f->name[0]) t->nfile++;
    }
    return t->id > 0;
}

int tb_parse_link(const char *json, int status, char *out, size_t n, char *err, size_t errn)
{
    const char *data;
    out[0] = 0;
    if (!tb_parse_answer(json, status, &data, err, errn)) return 0;
    if (!data || !json_str_at(data, out, n) || (strncmp(out, "https://", 8) && strncmp(out, "http://", 7))) {
        out[0] = 0;
        snprintf(err, errn, "TorBox gave no link for the file");
        return 0;
    }
    return 1;
}

/* ---------- magnet links ---------- */

int tb_magnet_ok(const char *m)
{
    size_t len = strlen(m);
    if (len < 20 || len >= MAGNET_MAX || strncasecmp(m, "magnet:?", 8)) return 0;
    for (size_t i = 0; i < len; i++)
        if ((unsigned char)m[i] <= ' ' || m[i] == 127) return 0;
    for (const char *p = m + 7; (p = strchr(p, 'x')) != NULL; p++)
        if ((p[-1] == '?' || p[-1] == '&') && (!strncasecmp(p, "xt=urn:btih:", 12) || !strncasecmp(p, "xt=urn:btmh:", 12))) return 1;
    return 0;
}

static int hexval(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

int tb_magnet_name(const char *m, char *out, size_t n)
{
    const char *p = strchr(m, '?');
    size_t o = 0;
    out[0] = 0;
    while (p && strncmp(p + 1, "dn=", 3)) p = strchr(p + 1, '&');
    if (!p || n == 0) return 0;
    for (p += 4; *p && *p != '&' && o + 1 < n; p++) {
        char c = *p;
        if (c == '+') c = ' ';
        else if (c == '%' && hexval(p[1]) >= 0 && hexval(p[2]) >= 0) {
            c = (char)(hexval(p[1]) * 16 + hexval(p[2]));
            p += 2;
        }
        if ((unsigned char)c >= ' ') out[o++] = c;
    }
    out[o] = 0;
    return o > 0;
}

int tb_web_link_ok(const char *link)
{
    size_t len = strlen(link);
    if (len < 10 || len >= MAGNET_MAX || (strncasecmp(link, "https://", 8) && strncasecmp(link, "http://", 7))) return 0;
    for (size_t i = 0; i < len; i++)
        if ((unsigned char)link[i] <= ' ' || link[i] == 127) return 0;
    return 1;
}

/* The host of a link, for its name until TorBox gives one */
static void host_of(const char *link, char *out, size_t n)
{
    const char *h = strstr(link, "://");
    h = h ? h + 3 : link;
    snprintf(out, n, "%.*s", (int)strcspn(h, "/?#:"), h);
}

/* ---------- talking to TorBox ---------- */

static const char *api_base(void)
{
#if defined(__PROSPERO__) || defined(PS4DM_SCEHTTP)
    return TB_API;
#else
    /* The mock server on a PC */
    const char *e = getenv("PS4DM_TORBOX");
    return e && e[0] ? e : TB_API;
#endif
}

/* path is the API's, after /v1/api. A certificate TorBox's is not trusted with goes on unchecked, as
 * downloads do by default, and is said in the log. */
static int call(const char *method, const char *path, const char *key, const char *type, const char *body, size_t body_len,
                char *out, size_t n, int *status, char *err, size_t errn)
{
    char url[HTTP_URL_MAX], auth[SETTINGS_KEY_MAX + 16] = "";
    snprintf(url, sizeof(url), "%s%s", api_base(), path);
    if (key && key[0]) snprintf(auth, sizeof(auth), "Bearer %s", key);
    int insecure = __atomic_load_n(&g_insecure, __ATOMIC_RELAXED);
    int ok = http_call(method, url, insecure, auth[0] ? auth : NULL, type, body, body_len, out, n, status, err, errn);
#ifdef TB_UNCHECKED_FALLBACK
    /* For a console that has no trusted roots. The key travels in this request, so the PC build, which
     * has the system's roots, does not do this: a certificate that fails is an error there. */
    if (!ok && !insecure && !settings_verify_certs() && strstr(err, "certificate")) {
        log_line("torbox: the certificate of the API was not trusted (%s); going on without checking it", err);
        __atomic_store_n(&g_insecure, 1, __ATOMIC_RELAXED);
        ok = http_call(method, url, 1, auth[0] ? auth : NULL, type, body, body_len, out, n, status, err, errn);
    }
#endif
    if (!ok) log_line("torbox: %s %.*s: %s", method, (int)strcspn(path, "?"), path, err);
    return ok;
}

static int key_ok(const char *key)
{
    size_t len = strlen(key);
    if (len < 8 || len >= SETTINGS_KEY_MAX) return 0;
    for (size_t i = 0; i < len; i++)
        if (!isalnum((unsigned char)key[i]) && key[i] != '-' && key[i] != '_') return 0;
    return 1;
}

int tb_check_key(const char *key, char *err, size_t errn)
{
    const char *data;
    int status = 0;
    if (!key_ok(key)) {
        snprintf(err, errn, "this is not a TorBox key: it is in the TorBox settings, under API key");
        return 0;
    }
    char *out = malloc(SMALL_MAX);
    if (!out) {
        snprintf(err, errn, "out of memory");
        return 0;
    }
    int ok = call("GET", "/user/me", key, NULL, NULL, 0, out, SMALL_MAX, &status, err, errn) &&
             tb_parse_answer(out, status, &data, err, errn);
    if (!ok && (status == 401 || status == 403)) snprintf(err, errn, "TorBox did not accept this key");
    free(out);
    log_line("torbox: key %s (HTTP %d)", ok ? "accepted" : "not accepted", status);
    return ok;
}

int tb_file_link(const char *url, char *out, size_t n, char *err, size_t errn)
{
    char prefix[256], web[256], key[SETTINGS_KEY_MAX], path[HTTP_URL_MAX];
    int status = 0;
    snprintf(prefix, sizeof(prefix), "%s/torrents/requestdl?", api_base());
    snprintf(web, sizeof(web), "%s/webdl/requestdl?", api_base());
    if (strncmp(url, prefix, strlen(prefix)) && strncmp(url, web, strlen(web))) return 0;
    if (!settings_torbox_key(key, sizeof(key))) {
        snprintf(err, errn, "there is no TorBox key: save it again on the page");
        return -1;
    }
    /* The key goes in the query here: that is how TorBox takes it for file links */
    snprintf(path, sizeof(path), "%s&token=%s", url + strlen(api_base()), key);
    char *ans = malloc(SMALL_MAX);
    int ok = ans && call("GET", path, NULL, NULL, NULL, 0, ans, SMALL_MAX, &status, err, errn) &&
             tb_parse_link(ans, status, out, n, err, errn);
    if (!ans) snprintf(err, errn, "out of memory");
    free(ans);
    memset(path, 0, sizeof(path));
    memset(key, 0, sizeof(key));
    if (ok) {
        /* 0.16.34: only the server's name, never the path or query (they carry tokens) */
        char host[128] = "";
        const char *h = strstr(out, "://");
        if (h) {
            h += 3;
            size_t k = strcspn(h, "/?#");
            if (k >= sizeof(host)) k = sizeof(host) - 1;
            memcpy(host, h, k);
            host[k] = 0;
        }
        log_line("torbox: a file link was given, on %s", host[0] ? host : "an unknown server");
    }
    return ok ? 1 : -1;
}

/* ---------- the list ---------- */

/* Clears memory that held a password, in a way the compiler keeps */
static void wipe(void *p, size_t n)
{
    volatile unsigned char *v = p;
    while (n--) *v++ = 0;
}

static job_t *find(int id)
{
    for (int i = 0; i < MAX_JOBS; i++)
        if (g_job[i].used && g_job[i].id == id) return &g_job[i];
    return NULL;
}

static void save_locked(void)
{
    jb_t b;
    char tmp[sizeof(g_file) + 8];
    jb_init(&b);
    jb_printf(&b, "{\"next_id\":%d,\"jobs\":[", g_next_id);
    int first = 1;
    for (int i = 0; i < MAX_JOBS; i++) {
        const job_t *j = &g_job[i];
        if (!j->used) continue;
        /* The files are asked for again after a restart */
        int st = j->state == J_CHOOSE ? J_WAITING : j->state;
        jb_printf(&b, "%s{\"id\":%d,\"torrent_id\":%d,\"conns\":%d,\"state\":\"%s\",\"hash\":", first ? "" : ",", j->id, j->torrent_id,
                  j->conns, k_state[st]);
        jb_str(&b, j->hash);
        jb_printf(&b, ",\"name\":");
        jb_str(&b, j->name);
        jb_printf(&b, ",\"dir\":");
        jb_str(&b, j->dir);
        jb_printf(&b, ",\"after\":%d,\"after_del\":%d", j->after.on, j->after.del);
        jb_printf(&b, ",\"web\":%d,\"link\":", j->web);
        jb_str(&b, j->state == J_ADDING ? j->link : "");
        jb_printf(&b, ",\"error\":");
        jb_str(&b, j->error);
        jb_printf(&b, "}");
        first = 0;
    }
    jb_printf(&b, "]}\n");
    snprintf(tmp, sizeof(tmp), "%s.tmp", g_file);
    FILE *f = b.failed ? NULL : fopen(tmp, "wb");
    int ok = f && fwrite(b.buf, 1, b.len, f) == b.len;
    if (f && fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, g_file) != 0) log_line("torbox: list not saved (%s)", strerror(errno));
    jb_free(&b);
}

static void load(void)
{
    FILE *f = fopen(g_file, "rb");
    char *s = f ? big_alloc(ANSWER_MAX) : NULL;
    if (s) memset(s, 0, ANSWER_MAX);
    int n = 0;
    if (s && fread(s, 1, ANSWER_MAX - 1, f) > 0) {
        const char *p = json_get(s, "jobs"), *item;
        g_next_id = (int)json_num(s, "next_id", 1);
        while (p && n < MAX_JOBS && (p = json_next(p, &item)) != NULL) {
            job_t *j = &g_job[n];
            char st[16] = "";
            memset(j, 0, sizeof(*j));
            j->id = (int)json_num(item, "id", 0);
            j->torrent_id = (int)json_num(item, "torrent_id", 0);
            j->conns = (int)json_num(item, "conns", TB_CONNS);
            json_str(item, "hash", j->hash, sizeof(j->hash));
            json_str(item, "name", j->name, sizeof(j->name));
            json_str(item, "dir", j->dir, sizeof(j->dir));
            if (!json_str(item, "link", j->link, sizeof(j->link))) json_str(item, "magnet", j->link, sizeof(j->link));
            j->web = json_bool(item, "web", 0);
            j->after.on = (int)json_num(item, "after", 0);
            j->after.del = (int)json_num(item, "after_del", 0);
            json_str(item, "error", j->error, sizeof(j->error));
            json_str(item, "state", st, sizeof(st));
            j->state = J_FAILED;
            for (int k = 0; k < 4; k++)
                if (!strcmp(st, k_state[k])) j->state = k;
            if (j->id <= 0 || !j->dir[0] || (j->state == J_ADDING && !j->link[0])) continue;
            j->used = 1;
            if (j->id >= g_next_id) g_next_id = j->id + 1;
            n++;
        }
    }
    big_free(s);
    if (f) fclose(f);
    log_line("torbox: %d link(s) in the list", n);
}

static void fail_locked(job_t *j, const char *msg)
{
    j->state = J_FAILED;
    snprintf(j->error, sizeof(j->error), "%s", msg);
    j->link[0] = 0;
    log_line("torbox %d: failed: %s", j->id, msg);
    save_locked();
}

/* Each file a download of its own. Returns how many were added; err says why one was not. */
static int add_files(int id, int web, const char *dir, int conns, int torrent_id, const tb_file_t *files, const int *ids, int n,
                     const after_t *af, char *err, size_t errn)
{
    char url[512], name[256];
    int added = 0;
    for (int i = 0; i < n; i++) {
        const tb_file_t *f = NULL;
        for (int k = 0; k < TB_MAX_FILES && !f; k++)
            if (files[k].name[0] && files[k].id == ids[i]) f = &files[k];
        if (!f) continue;
        if (web) snprintf(url, sizeof(url), "%s/webdl/requestdl?web_id=%d&file_id=%d", api_base(), torrent_id, f->id);
        else snprintf(url, sizeof(url), "%s/torrents/requestdl?torrent_id=%d&file_id=%d", api_base(), torrent_id, f->id);
        fs_clean_name(f->name, name, sizeof(name));
        int did = dl_add(url, dir, name, conns > 0 ? conns : TB_CONNS, !settings_verify_certs(), NULL, err, errn);
        if (did && af && af->on) dl_set_after(did, af->del, af->pw);
        /* handed to the daemon: did it take it? (a USB drive that was removed meanwhile, say) -- 0.16.20 */
        if (did < 0 && dl_wait_add_answer(4000, NULL, err, errn) == 0) {
            log_line("torbox %d: the daemon refused %s: %s", id, name, err);
            did = 0;
        }
        if (did) added++;
    }
    log_line("torbox %d: %d of %d file(s) added to the downloads%s", id, added, n, af && af->on ? ", marked to extract and install" : "");
    return added;
}

/* ---------- following them ---------- */

static void step_add(int id, const char *key)
{
    static char body[MAGNET_MAX + 512], ans[SMALL_MAX], hash[64];
    char err[192] = "";
    int status = 0, torrent_id = 0;
    pthread_mutex_lock(&g_lock);
    job_t *j = find(id);
    int web = j && j->web;
    int len = j ? snprintf(body, sizeof(body), "--" BOUNDARY "\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n%s\r\n--" BOUNDARY "--\r\n",
                           web ? "link" : "magnet", j->link)
                : 0;
    pthread_mutex_unlock(&g_lock);
    if (!j) return;
    int answered = call("POST", web ? "/webdl/createwebdownload" : "/torrents/createtorrent", key, "multipart/form-data; boundary=" BOUNDARY, body, (size_t)len, ans,
                        sizeof(ans), &status, err, sizeof(err));
    int ok = answered && tb_parse_created(ans, status, &torrent_id, hash, sizeof(hash), err, sizeof(err));
    memset(body, 0, sizeof(body));
    pthread_mutex_lock(&g_lock);
    j = find(id);
    if (j && ok) {
        j->state = J_WAITING;
        j->torrent_id = torrent_id;
        snprintf(j->hash, sizeof(j->hash), "%s", hash);
        j->link[0] = 0;
        j->error[0] = 0;
        j->next = now_ms();
        log_line("torbox %d: TorBox took it (%s %d%s)", id, web ? "web download" : "torrent", torrent_id, torrent_id ? "" : ", queued");
        save_locked();
    } else if (j && !answered && ++j->tries < MAX_TRIES) {
        j->next = now_ms() + RETRY_MS;
    } else if (j) {
        fail_locked(j, err);
    }
    pthread_mutex_unlock(&g_lock);
}

/* A torrent TorBox queued has no id yet: it is looked for by its hash in the list */
static const char *by_hash(const char *ans, const char *hash)
{
    const char *p = object_of(ans), *item;
    char h[64];
    p = p ? json_get(p, "data") : NULL;
    if (p && *p != '[') p = NULL;
    while (p && (p = json_next(p, &item)) != NULL)
        if (*item == '{' && json_str(item, "hash", h, sizeof(h)) && !strcasecmp(h, hash)) return item;
    return NULL;
}

static void step_follow(int id, const char *key)
{
    static char ans[ANSWER_MAX], path[128], hash[64];
    static tb_torrent_t t;
    static tb_file_t files[TB_MAX_FILES];
    static int ids[TB_MAX_FILES];
    char err[192] = "", dir[FS_PATH_MAX];
    const char *data = NULL, *obj;
    int status = 0, torrent_id, conns = 0, web;
    after_t af;
    memset(&af, 0, sizeof(af));
    pthread_mutex_lock(&g_lock);
    job_t *j = find(id);
    torrent_id = j ? j->torrent_id : 0;
    web = j && j->web;
    snprintf(hash, sizeof(hash), "%s", j ? j->hash : "");
    pthread_mutex_unlock(&g_lock);
    if (!j) return;
    const char *list = web ? "/webdl/mylist" : "/torrents/mylist";
    if (torrent_id > 0) snprintf(path, sizeof(path), "%s?id=%d&bypass_cache=true", list, torrent_id);
    else snprintf(path, sizeof(path), "%s?bypass_cache=true&files=false", list);
    int answered = call("GET", path, key, NULL, NULL, 0, ans, sizeof(ans), &status, err, sizeof(err));
    int ok = answered && tb_parse_answer(ans, status, &data, err, sizeof(err));
    obj = !ok ? NULL : torrent_id > 0 ? data : by_hash(ans, hash);
    int got = obj && tb_parse_torrent(obj, &t);
    int ready = got && t.finished && t.present && t.nfile > 0;
    /* A site TorBox could not get the file from */
    int broken = got && !t.finished && (!strncasecmp(t.state, "failed", 6) || !strncasecmp(t.state, "error", 5));

    pthread_mutex_lock(&g_lock);
    j = find(id);
    if (!j || j->state != J_WAITING) {
        pthread_mutex_unlock(&g_lock);
        return;
    }
    j->next = now_ms() + (answered ? POLL_MS : RETRY_MS);
    if (ok && torrent_id > 0 && !got) {
        fail_locked(j, "TorBox did not describe the download");
    } else if (broken) {
        snprintf(err, sizeof(err), "TorBox could not download it%s%s", t.error[0] ? ": " : "", t.error);
        fail_locked(j, err);
    } else if (!ok && status == 404) {
        fail_locked(j, "the torrent is no longer in the TorBox account");
    } else if (!ok && answered && status != 429 && status < 500) {
        fail_locked(j, err);
    } else if (!ok) {
        snprintf(j->error, sizeof(j->error), "%s", err);  /* shown while it tries again */
    } else if (got) {
        j->torrent_id = t.id;
        if (t.name[0]) snprintf(j->name, sizeof(j->name), "%s", t.name);
        j->progress = t.progress;
        j->size = t.size;
        j->speed = t.speed;
        j->error[0] = 0;
        if (ready) {
            memcpy(j->file, t.file, sizeof(j->file));
            j->nfile = t.nfile;
            j->state = J_CHOOSE;
            log_line("torbox %d: ready in TorBox, %d file(s)", id, t.nfile);
        }
        if (!torrent_id) save_locked();
    }
    int one = j->state == J_CHOOSE && j->nfile == 1;
    if (one) {
        memcpy(files, j->file, sizeof(files));
        ids[0] = j->file[0].id;
        snprintf(dir, sizeof(dir), "%s", j->dir);
        torrent_id = j->torrent_id;
        conns = j->conns;
        af = j->after;
    }
    pthread_mutex_unlock(&g_lock);

    /* One file: no question */
    if (!one) return;
    int added = add_files(id, web, dir, conns, torrent_id, files, ids, 1, &af, err, sizeof(err));
    wipe(&af, sizeof(af));
    pthread_mutex_lock(&g_lock);
    j = find(id);
    if (j && added) {
        j->used = 0;
        save_locked();
    } else if (j) {
        fail_locked(j, err);
    }
    pthread_mutex_unlock(&g_lock);
}

static void fallback_tick(void);

static void *worker(void *arg)
{
    char key[SETTINGS_KEY_MAX];
    (void)arg;
    while (g_running) {
        int id = 0, state = 0;
        long long now = now_ms();
        pthread_mutex_lock(&g_lock);
        for (int i = 0; i < MAX_JOBS && !id; i++) {
            job_t *j = &g_job[i];
            if (j->used && (j->state == J_ADDING || j->state == J_WAITING) && j->next <= now) {
                id = j->id;
                state = j->state;
            }
        }
        if (id && !settings_torbox_key(key, sizeof(key))) {
            fail_locked(find(id), "there is no TorBox key: save it on the page and send the link again");
            id = 0;
        }
        pthread_mutex_unlock(&g_lock);
        if (!id) {
            fallback_tick();
            sleep_ms(250);
            continue;
        }
        if (state == J_ADDING) step_add(id, key);
        else step_follow(id, key);
        memset(key, 0, sizeof(key));
    }
    return NULL;
}

/* ---------- handing a download over to TorBox when its link fails as a page or crawls ---------- */

#define FB_EVERY_MS    5000
#define FB_LOOK_MS     90000                 /* how long a download runs before its speed is judged */
#define FB_SLOW        (1024.0 * 1024.0)     /* bytes a second under which it is slow */
#define FB_MIN_LEFT    (150LL * 1024 * 1024) /* what must be left for the change to be worth it */
#define FB_MIN_ETA_S   (15 * 60)
#define FB_TRACK       64

static struct { int id; long long since, done0; } g_fb_run[FB_TRACK];
static int g_fb_done[FB_TRACK], g_fb_pos; /* downloads already looked at for a hand-over (a ring) */
static int g_fb_waiting;                  /* the last download said to wait for the list of sites */
static char g_fb_sent[8][HTTP_URL_MAX];   /* links already handed over (a ring): the same link goes once */
static int g_fb_sent_pos;

static int fb_tried(int id)
{
    for (int i = 0; i < FB_TRACK; i++)
        if (g_fb_done[i] == id) return 1;
    return 0;
}

static void fb_mark(int id)
{
    g_fb_done[g_fb_pos] = id;
    g_fb_pos = (g_fb_pos + 1) % FB_TRACK;
}

/* how long d has been running and what it had then, from the first time it was seen running */
static int fb_slow(const dl_snap_t *d, long long now, char *why, size_t whyn)
{
    int k = -1, free_k = -1;
    for (int i = 0; i < FB_TRACK; i++) {
        if (g_fb_run[i].id == d->id) k = i;
        else if (!g_fb_run[i].id && free_k < 0) free_k = i;
    }
    if (k < 0) {
        if (free_k >= 0) {
            g_fb_run[free_k].id = d->id;
            g_fb_run[free_k].since = now;
            g_fb_run[free_k].done0 = d->done;
        }
        return 0;
    }
    long long ms = now - g_fb_run[k].since;
    if (ms < FB_LOOK_MS || d->size <= 0) return 0;
    double avg = (double)(d->done - g_fb_run[k].done0) * 1000.0 / (double)ms;
    long long left = d->size - d->done;
    if (avg >= FB_SLOW || left < FB_MIN_LEFT || (avg > 0 && (double)left / avg < FB_MIN_ETA_S)) return 0;
    snprintf(why, whyn, "%.2f MB/s for %lld s, %lld MB left", avg / (1024.0 * 1024.0), ms / 1000, left / (1024 * 1024));
    return 1;
}

static void fallback_tick(void)
{
    static dl_snap_t snap[64];
    static long long last;
    long long now = now_ms();
    char key[SETTINGS_KEY_MAX], why[128], err[192];
    if (now - last < FB_EVERY_MS) return;
    last = now;
    static int said = -1;
    int on = settings_tb_fallback() && settings_torbox_key(key, sizeof(key));
    memset(key, 0, sizeof(key));
    int turned_on = on && said != 1;
    if (on != said) {
        log_line("torbox: switching downloads to TorBox by themselves is %s", on ? "on" : "off (no key, or turned off in Options)");
        said = on;
    }
    if (!on) return;
    int n = dl_snapshot(snap, 64);
    if (turned_on) {
        /* what had already failed before the watch began stays as it is: only new failures are handed over */
        int old = 0;
        for (int i = 0; i < n; i++)
            if (snap[i].failed && !fb_tried(snap[i].id)) {
                fb_mark(snap[i].id);
                old++;
            }
        if (old) log_line("torbox: %d download(s) had failed before: left as they are (\"TorBox\" on the card sends one)", old);
    }
    /* forget the speed of downloads that no longer run */
    for (int i = 0; i < FB_TRACK; i++) {
        int on = 0;
        for (int j = 0; j < n && !on; j++) on = snap[j].id == g_fb_run[i].id && snap[j].running;
        if (!on) g_fb_run[i].id = 0;
    }
    for (int i = 0; i < n; i++) {
        const dl_snap_t *d = &snap[i];
        if (fb_tried(d->id)) continue;
        int page = d->failed && d->page_error && !d->pass_error && !d->cert_error;
        int slow = !page && d->running && fb_slow(d, now, why, sizeof(why));
        if (!page && !slow) continue;
        int takes = tb_takes(d->url);
        if (takes < 0) {
            /* the list of sites has not come yet: look again later (said once) */
            if (g_fb_waiting != d->id) log_line("torbox: dl %d %s: waiting for TorBox's list of sites to decide", d->id, page ? "opened a web page" : "is slow");
            g_fb_waiting = d->id;
            continue;
        }
        if (!takes) {
            log_line("torbox: dl %d %s, but TorBox does not take its site: it stays here", d->id, page ? "opened a web page" : "is slow");
            fb_mark(d->id);
            continue;
        }
        fb_mark(d->id);
        int dup = 0;
        for (int k = 0; k < 8 && !dup; k++) dup = g_fb_sent[k][0] && !strcmp(g_fb_sent[k], d->url);
        if (dup) {
            log_line("torbox: dl %d: the same link was already handed to TorBox: left here", d->id);
            continue;
        }
        snprintf(g_fb_sent[g_fb_sent_pos], sizeof(g_fb_sent[0]), "%s", d->url);
        g_fb_sent_pos = (g_fb_sent_pos + 1) % 8;
        err[0] = 0;
        int id = tb_add(d->url, d->dir, d->conns, err, sizeof(err));
        if (!id) {
            log_line("torbox: dl %d could go through TorBox, but: %s", d->id, err);
            continue;
        }
        if (d->after) tb_set_after(id, d->after_del, "");
        dl_remove(d->id);
        log_line("torbox: dl %d %s: handed to TorBox (torbox %d)%s", d->id, page ? "opened a web page" : why, id,
                 d->after ? ", still marked to extract and install" : "");
    }
}

/* ---------- API ---------- */

int tb_init(const char *state_dir)
{
    pthread_mutex_lock(&g_lock);
    memset(g_job, 0, sizeof(g_job));
    snprintf(g_file, sizeof(g_file), "%s/torbox.json", state_dir);
    load();
    pthread_mutex_unlock(&g_lock);
    g_running = 1;
    if (!thread_start(&g_thread, worker, NULL, "torbox")) {
        g_running = 0;
        return 0;
    }
    return 1;
}

void tb_stop(void)
{
    if (!g_running) return;
    g_running = 0;
    pthread_join(g_thread, NULL);
    pthread_mutex_lock(&g_lock);
    save_locked();
    pthread_mutex_unlock(&g_lock);
}

/* ---------- which sites TorBox takes (its public list, asked at most once a day) ---------- */

#define HOSTS_MAX     512
#define HOSTS_BODY    (768 * 1024)
#define HOSTS_FRESH   (24 * 3600)
#define HOSTS_RETRY   (10 * 60)

static pthread_mutex_t g_hosts_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_host[HOSTS_MAX][64];
static int g_nhost, g_hosts_busy;
static time_t g_hosts_at, g_hosts_tried;

/* 1 for a mirror of VikingFile (vik1ngf1le.online, vikingf1le.site ...): same file ids as vikingfile.com */
static int viking_mirror(const char *host, size_t len)
{
    const char *p = host;
    if (len < 11 || strncasecmp(p, "vik", 3)) return 0;
    p += 3;
    if (*p != 'i' && *p != 'I' && *p != '1') return 0;
    p++;
    if (strncasecmp(p, "ngf", 3)) return 0;
    p += 3;
    if (*p != 'i' && *p != 'I' && *p != '1') return 0;
    p++;
    return !strncasecmp(p, "le.", 3) && (size_t)(p + 3 - host) < len;
}

int tb_canonical_link(const char *link, char *out, size_t n)
{
    const char *h = strstr(link, "://");
    if (!h) return 0;
    h += 3;
    if (!strncasecmp(h, "www.", 4)) h += 4;
    size_t len = strcspn(h, "/?#:");
    if (!viking_mirror(h, len) || (len == 14 && !strncasecmp(h, "vikingfile.com", 14))) return 0;
    int k = snprintf(out, n, "https://vikingfile.com%s", h + len);
    return k > 0 && (size_t)k < n;
}

static void *hosts_fetch(void *arg)
{
    (void)arg;
    char *ans = big_alloc(HOSTS_BODY), err[192] = "", key[SETTINGS_KEY_MAX] = "";
    int status = 0, n = 0;
    static char got[HOSTS_MAX][64];
    /* The list is public; with the key TorBox also counts this account's use */
    if (!settings_torbox_key(key, sizeof(key))) key[0] = 0;
    int answered = ans && call("GET", "/webdl/hosters", key, NULL, NULL, 0, ans, HOSTS_BODY, &status, err, sizeof(err));
    memset(key, 0, sizeof(key));
    if (answered && status != 200) snprintf(err, sizeof(err), "HTTP %d", status);
    if (answered && status == 200) {
        const char *data = json_get(ans, "data"), *item;
        const char *p = data && *data == '[' ? data : NULL;
        while (p && n < HOSTS_MAX && (p = json_next(p, &item)) != NULL) {
            if (*item != '{' || !json_bool(item, "status", 0)) continue;
            const char *d = json_get(item, "domains"), *one;
            const char *q = d && *d == '[' ? d : NULL;
            while (q && n < HOSTS_MAX && (q = json_next(q, &one)) != NULL)
                if (json_str_at(one, got[n], sizeof(got[n])) && got[n][0]) n++;
        }
    }
    big_free(ans);
    pthread_mutex_lock(&g_hosts_lock);
    g_hosts_tried = time(NULL);
    if (n > 0) {
        memcpy(g_host, got, sizeof(got));
        g_nhost = n;
        g_hosts_at = g_hosts_tried;
    }
    g_hosts_busy = 0;
    pthread_mutex_unlock(&g_hosts_lock);
    if (n > 0) log_line("torbox: %d site(s) TorBox takes now", n);
    else log_line("torbox: the list of sites did not come (%s)", err[0] ? err : status ? "unexpected answer" : "no answer");
    return NULL;
}

/* Asks for the list again when it is a day old (with the hosts lock held) */
static void hosts_refresh_locked(void)
{
    time_t now = time(NULL);
    int stale = now - g_hosts_at > HOSTS_FRESH && now - g_hosts_tried > HOSTS_RETRY;
    if (stale && !g_hosts_busy) {
        /* with the project's stack size: the console's default one is small for a TLS handshake */
        pthread_t th;
        g_hosts_busy = 1;
        g_hosts_tried = now;
        if (thread_start(&th, hosts_fetch, NULL, "torbox-sites")) pthread_detach(th);
        else g_hosts_busy = 0;
    }
}

int tb_takes(const char *url)
{
    const char *h = url ? strstr(url, "://") : NULL;
    if (!h || (strncasecmp(url, "http://", 7) && strncasecmp(url, "https://", 8))) return 0;
    h += 3;
    if (!strncasecmp(h, "www.", 4)) h += 4;
    size_t len = strcspn(h, "/?#:");
    char host[128];
    if (!len || len >= sizeof(host)) return 0;
    if (viking_mirror(h, len)) snprintf(host, sizeof(host), "vikingfile.com");
    else {
        for (size_t i = 0; i < len; i++) host[i] = (char)tolower((unsigned char)h[i]);
        host[len] = 0;
    }
    size_t hl = strlen(host);
    int yes = 0;
    pthread_mutex_lock(&g_hosts_lock);
    hosts_refresh_locked();
    if (!g_nhost) yes = -1;
    for (int i = 0; i < g_nhost && !yes; i++) {
        size_t dl = strlen(g_host[i]);
        yes = !strcasecmp(host, g_host[i]) || (hl > dl + 1 && host[hl - dl - 1] == '.' && !strcasecmp(host + hl - dl, g_host[i]));
    }
    pthread_mutex_unlock(&g_hosts_lock);
    return yes;
}

void tb_hosts_json(jb_t *b)
{
    pthread_mutex_lock(&g_hosts_lock);
    hosts_refresh_locked();
    jb_printf(b, "{\"ok\":true,\"hosts\":[");
    for (int i = 0; i < g_nhost; i++) {
        if (i) jb_printf(b, ",");
        jb_str(b, g_host[i]);
    }
    jb_printf(b, "]}");
    pthread_mutex_unlock(&g_hosts_lock);
}

int tb_add(const char *link, const char *dir, int conns, char *err, size_t errn)
{
    char canon[MAGNET_MAX];
    if (link && strncasecmp(link, "magnet:", 7) && tb_canonical_link(link, canon, sizeof(canon))) {
        log_line("torbox: a VikingFile mirror, sent as vikingfile.com");
        link = canon;
    }
    if (link && strncasecmp(link, "magnet:", 7)) {
        /* Which site and path TorBox gets, without the query (it may hold a token) */
        const char *h = strstr(link, "://");
        h = h ? h + 3 : link;
        log_line("torbox: sending a link of %.*s", (int)(strcspn(h, "?#") > 160 ? 160 : strcspn(h, "?#")), h);
    }
    char resolved[FS_PATH_MAX], key[SETTINGS_KEY_MAX];
    struct stat st;
    if (!settings_torbox_key(key, sizeof(key))) {
        snprintf(err, errn, "TorBox needs your key: save it in the TorBox box");
        return 0;
    }
    memset(key, 0, sizeof(key));
    int web = link && !strncasecmp(link, "magnet:", 7) ? 0 : 1;
    if (!link || (!web && !tb_magnet_ok(link))) {
        snprintf(err, errn, "this magnet link is not complete");
        return 0;
    }
    if (web && !tb_web_link_ok(link)) {
        snprintf(err, errn, "the link must start with http:// or https://");
        return 0;
    }
    if (!fs_resolve(dir, resolved, sizeof(resolved)) || stat(resolved, &st) != 0 || !S_ISDIR(st.st_mode)) {
        /* A USB/external drive is outside the app's sandbox, but with a daemon running the files TorBox
         * prepares are handed to it (dl_add relays them), and the daemon checks the folder: take it as
         * written, like dl_add does (0.16.20 -- a TorBox link to /mnt/usb0 was refused here before). */
        if (!dl_is_passive() || !dir || dir[0] != '/' || strstr(dir, "/..") || strlen(dir) >= sizeof(resolved)) {
            snprintf(err, errn, "the folder is outside the allowed drives");
            return 0;
        }
        snprintf(resolved, sizeof(resolved), "%s", dir);
        log_line("torbox: %s is outside the app's sandbox; the daemon will check it when the files are ready", dir);
    }
    pthread_mutex_lock(&g_lock);
    job_t *j = NULL;
    for (int i = 0; i < MAX_JOBS && !j; i++)
        if (!g_job[i].used) j = &g_job[i];
    if (!j) {
        pthread_mutex_unlock(&g_lock);
        snprintf(err, errn, "there are already %d links waiting for TorBox", MAX_JOBS);
        return 0;
    }
    memset(j, 0, sizeof(*j));
    j->used = 1;
    j->id = g_next_id++;
    j->state = J_ADDING;
    j->conns = conns > 0 && conns <= DL_MAX_CONNS ? conns : TB_CONNS;
    j->web = web;
    snprintf(j->link, sizeof(j->link), "%s", link);
    snprintf(j->dir, sizeof(j->dir), "%s", resolved);
    if (web) {
        if (!http_url_name(link, j->name, sizeof(j->name))) host_of(link, j->name, sizeof(j->name));
    } else {
        tb_magnet_name(link, j->name, sizeof(j->name));
    }
    int id = j->id;
    save_locked();
    pthread_mutex_unlock(&g_lock);
    log_line("torbox %d: %s added, to %s", id, web ? "a site's link" : "a magnet link", resolved);
    return id;
}

int tb_set_after(int id, int del_archive, const char *password)
{
    const char *pw = password ? password : "";
    if (strlen(pw) >= sizeof(((after_t *)0)->pw)) return 0;
    pthread_mutex_lock(&g_lock);
    job_t *j = find(id);
    if (j) {
        j->after.on = 1;
        j->after.del = del_archive ? 1 : 0;
        snprintf(j->after.pw, sizeof(j->after.pw), "%s", pw);
        save_locked();
    }
    pthread_mutex_unlock(&g_lock);
    return j != NULL;
}

int tb_pick(int id, const int *ids, int n, char *err, size_t errn)
{
    static tb_file_t files[TB_MAX_FILES];
    char dir[FS_PATH_MAX];
    int torrent_id = 0, conns = 0, web = 0;
    after_t af;
    memset(&af, 0, sizeof(af));
    pthread_mutex_lock(&g_lock);
    job_t *j = find(id);
    int ok = j && j->state == J_CHOOSE;
    if (ok) {
        memcpy(files, j->file, sizeof(files));
        snprintf(dir, sizeof(dir), "%s", j->dir);
        torrent_id = j->torrent_id;
        conns = j->conns;
        web = j->web;
        af = j->after;
    }
    pthread_mutex_unlock(&g_lock);
    if (!ok) {
        snprintf(err, errn, "this download is not waiting for a choice");
        return 0;
    }
    if (n <= 0) {
        snprintf(err, errn, "no file was chosen");
        return 0;
    }
    int added = add_files(id, web, dir, conns, torrent_id, files, ids, n, &af, err, errn);
    wipe(&af, sizeof(af));
    pthread_mutex_lock(&g_lock);
    j = find(id);
    if (j && added) {
        j->used = 0;
        save_locked();
    }
    pthread_mutex_unlock(&g_lock);
    return added > 0;
}

int tb_remove(int id)
{
    pthread_mutex_lock(&g_lock);
    job_t *j = find(id);
    if (j) {
        j->used = 0;
        save_locked();
    }
    pthread_mutex_unlock(&g_lock);
    if (j) log_line("torbox %d: removed from the list", id);
    return j != NULL;
}

int tb_is_active(void)
{
    int active = 0;
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_JOBS && !active; i++) active = g_job[i].used && (g_job[i].state == J_ADDING || g_job[i].state == J_WAITING);
    pthread_mutex_unlock(&g_lock);
    return active;
}

int tb_screen_view(tb_view_t *out, int max)
{
    static tb_view_t last[8];
    static int nlast;
    if (max > 8) max = 8;
    if (pthread_mutex_trylock(&g_lock) != 0) { /* busy: the TV must not wait (menu-lag guard) */
        int n = nlast < max ? nlast : max;
        memcpy(out, last, (size_t)n * sizeof(*out));
        return n;
    }
    int n = 0;
    for (int id = INT_MAX; n < max;) { /* newest first: the highest id below the last one taken */
        const job_t *best = NULL;
        for (int i = 0; i < MAX_JOBS; i++) {
            const job_t *j = &g_job[i];
            if (!j->used || j->id >= id || (j->state != J_ADDING && j->state != J_WAITING)) continue;
            if (!best || j->id > best->id) best = j;
        }
        if (!best) break;
        tb_view_t *v = &out[n++];
        snprintf(v->name, sizeof(v->name), "%s", best->name[0] ? best->name : "TorBox");
        v->adding = best->state == J_ADDING;
        v->progress = best->progress;
        v->size = best->size;
        v->speed = best->speed;
        id = best->id;
    }
    memcpy(last, out, (size_t)n * sizeof(*out));
    nlast = n;
    pthread_mutex_unlock(&g_lock);
    return n;
}

void tb_json(jb_t *b)
{
    pthread_mutex_lock(&g_lock);
    jb_printf(b, "\"torbox\":[");
    int first = 1;
    for (int i = 0; i < MAX_JOBS; i++) {
        const job_t *j = &g_job[i];
        if (!j->used) continue;
        jb_printf(b, "%s{\"id\":%d,\"name\":", first ? "" : ",", j->id);
        jb_str(b, j->name);
        jb_printf(b, ",\"state\":\"%s\",\"progress\":%.3f,\"size\":%lld,\"speed\":%lld,\"error\":", k_state[j->state], j->progress, j->size,
                  j->speed);
        jb_str(b, j->error);
        jb_printf(b, ",\"files\":[");
        for (int k = 0; j->state == J_CHOOSE && k < j->nfile; k++) {
            jb_printf(b, "%s{\"id\":%d,\"size\":%lld,\"name\":", k ? "," : "", j->file[k].id, j->file[k].size);
            jb_str(b, j->file[k].name);
            jb_printf(b, "}");
        }
        jb_printf(b, "]}");
        first = 0;
    }
    jb_printf(b, "]");
    pthread_mutex_unlock(&g_lock);
}
