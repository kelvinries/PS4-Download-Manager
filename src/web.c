#include "web.h"
#include "dl.h"
#include "errtr.h"
#include "exhistory.h"
#include "extract.h"
#include "fs.h"
#include "history.h"
#include "http.h"
#include "json.h"
#include "log.h"
#include "pkg.h"
#include "settings.h"
#include "torbox.h"
#include "ui_text.h"
#include "update.h"
#include "util.h"
#include "version.h"
#include "web_index.h"  /* generated from web/index.html by tools/embed_web.py */

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define LOG_TAIL  32768
#define HEAD_MAX  16384
#define BODY_MAX  (1024 * 1024)
/* 0.16.55: the "Send report" relay (tools/report-worker) */
#define PSDM_REPORT_URL "https://ps4dm-report.ps4dm.workers.dev/e"
#define MAX_PATHS 256

static struct {
    int fd, port;
    pthread_t thread;
    volatile int running, exit_asked;
    long long started;
    char log_path[200];
    long long phone;            /* when a phone last asked for the state */
} g_web = { .fd = -1 };

static void write_all(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t w = write(fd, p, len);
        if (w <= 0) return;
        p += w;
        len -= (size_t)w;
    }
}

static void respond(int fd, int code, const char *type, const char *extra, const void *body, size_t len)
{
    char hdr[512];
    const char *text = code == 200 ? "OK" : code == 401 ? "Unauthorized" : code == 403 ? "Forbidden" : code == 404 ? "Not Found" : code == 409 ? "Conflict" : "Bad Request";
    int n = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\n"
                     "%sConnection: close\r\n\r\n",
                     code, text, type, len, extra ? extra : "");
    write_all(fd, hdr, (size_t)n);
    if (len) write_all(fd, body, len);
}

static void respond_json(int fd, int code, jb_t *b)
{
    if (b->failed) respond(fd, 500, "text/plain", NULL, "out of memory", 13);
    else respond(fd, code, "application/json", NULL, b->buf, b->len);
}

/* {"ok":true} or {"ok":false,"error":"..."} */
static void respond_result(int fd, int ok, const char *err)
{
    jb_t b;
    jb_init(&b);
    if (ok) {
        jb_printf(&b, "{\"ok\":true}");
    } else {
        jb_printf(&b, "{\"ok\":false,\"error\":");
        jb_str(&b, err && err[0] ? err : "not possible now");
        jb_printf(&b, "}");
    }
    respond_json(fd, ok ? 200 : 409, &b);
    jb_free(&b);
}

/* The value of key in a query string, URL-decoded */
static int query_get(const char *query, const char *key, char *out, size_t cap)
{
    size_t klen = strlen(key);
    for (const char *p = query; p && *p;) {
        if (!strncmp(p, key, klen) && p[klen] == '=') {
            p += klen + 1;
            size_t o = 0;
            while (*p && *p != '&' && o + 1 < cap) {
                if (*p == '%' && p[1] && p[2]) {
                    char hex[3] = { p[1], p[2], 0 };
                    out[o++] = (char)strtol(hex, NULL, 16);
                    p += 3;
                } else {
                    out[o++] = *p == '+' ? ' ' : *p;
                    p++;
                }
            }
            out[o] = 0;
            return 1;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    return 0;
}

#define PHONE_MS 6000

/* The "job":... part of the state. The app's own job wins when it is running one locally (a copy/move/
 * delete it does itself). Otherwise, when the daemon owns the queue, show the job the daemon is running
 * from the fsjob.json it writes beside the log -- so a handed-over extraction's progress bar appears. */
static void emit_job(jb_t *b)
{
    if (!fs_job_running() && dl_is_passive()) {
        char dir[300];
        snprintf(dir, sizeof(dir), "%s", g_web.log_path);
        char *sl = strrchr(dir, '/');
        if (sl) *sl = 0;
        char fp[320];
        snprintf(fp, sizeof(fp), "%s/fsjob.json", dir);
        FILE *f = fopen(fp, "rb");
        if (f) {
            char buf[1024];
            size_t n = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            buf[n] = 0;
            while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = 0;
            /* a copy/move/delete this app just finished: its result (or error) must reach the page,
             * unless the daemon is busy with a job right now */
            if (n && fs_job_recent() && !strstr(buf, "\"state\":\"running\"")) {
                fs_job_json(b);
                return;
            }
            if (n) {
                jb_printf(b, "\"job\":%s", buf);
                return;
            }
        }
        jb_printf(b, "\"job\":null");
    } else {
        fs_job_json(b);
    }
}

/* Drive sizes. On the console the app's own statfs is refused (EPERM, every call), so the only reliable
 * numbers come from the daemon, which runs unsandboxed and writes them to space.json (daemon/README.md
 * item 15). Prefer that file whenever it is there -- it is the last good reading, so the panel never
 * flickers to "unknown" -- and fall back to a live read only with no daemon (which still works on a PC). */
static void emit_roots(jb_t *b)
{
    char dir[300];
    snprintf(dir, sizeof(dir), "%s", g_web.log_path);
    char *sl = strrchr(dir, '/');
    if (sl) *sl = 0;
    char fp[320];
    snprintf(fp, sizeof(fp), "%s/space.json", dir);
    FILE *f = fopen(fp, "rb");
    if (f) {
        char buf[4096];
        size_t n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[n] = 0;
        while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = 0;
        if (n && buf[0] == '{') {
            jb_printf(b, "%s", buf);
            return;
        }
    }
    fs_roots_json(b);
}

static void send_state(int fd, const char *head)
{
    char agent[256];
    if (http_header(head, strlen(head), "User-Agent", agent, sizeof(agent)) &&
        (strstr(agent, "iPhone") || strstr(agent, "Android") || strstr(agent, "Mobile")))
        g_web.phone = now_ms();
    jb_t b;
    char ip[64] = "", address[96] = "";
    if (local_ipv4(ip, sizeof(ip))) snprintf(address, sizeof(address), "http://%s:%d", ip, g_web.port);
    jb_init(&b);
    jb_printf(&b, "{\"version\":\"%s\",\"build\":%d,\"lang\":\"%s\",\"lang_choice\":\"%s\",\"uptime\":%lld,\"roots_loaded\":%d,\"phone\":%s,\"address\":", PSDM_VERSION,
              PSDM_BUILD, ui_lang_code(), ui_lang_choice(), (now_ms() - g_web.started) / 1000, http_roots_loaded(),
              g_web.phone && now_ms() - g_web.phone < PHONE_MS ? "true" : "false");
    jb_str(&b, address);
    jb_printf(&b, ",");
    dl_state_json(&b);
    jb_printf(&b, ",");
    settings_refresh(); /* the daemon may have changed them (a renamed favourite folder) -- 0.16.30 */
    settings_json(&b);
    jb_printf(&b, ",");
    emit_job(&b);
    jb_printf(&b, ",");
    tb_json(&b);
    jb_printf(&b, ",");
    upd_json(&b);
    {
        /* 0.16.54: why the background service is or isn't running */
        char det[160];
        int dc = dl_daemon_diag(det, sizeof(det));
        jb_printf(&b, ",\"daemon_diag\":{\"code\":\"%s\",\"detail\":", dl_diag_key(dc));
        jb_str(&b, det);
        jb_printf(&b, "}");
    }
    jb_printf(&b, "}");
    respond_json(fd, 200, &b);
    jb_free(&b);
}

static char g_info[1536];
static pthread_mutex_t g_info_lock = PTHREAD_MUTEX_INITIALIZER;

void web_info_add(const char *line)
{
    pthread_mutex_lock(&g_info_lock);
    size_t n = strlen(g_info);
    if (n + strlen(line) + 2 < sizeof(g_info)) snprintf(g_info + n, sizeof(g_info) - n, "%s\n", line);
    pthread_mutex_unlock(&g_info_lock);
}

static void send_info(int fd)
{
    char copy[sizeof(g_info)];
    pthread_mutex_lock(&g_info_lock);
    memcpy(copy, g_info, sizeof(copy));
    pthread_mutex_unlock(&g_info_lock);
    respond(fd, 200, "text/plain; charset=utf-8", "", copy, strlen(copy));
}

static void send_log(int fd, const char *query)
{
    static char buf[LOG_TAIL];
    char since_s[24];
    /* 0.16.55: ?file=daemon reads daemon.txt beside the app log, for the page's "Send report" */
    char which[16], dpath[320];
    const char *path = g_web.log_path;
    if (query_get(query, "file", which, sizeof(which)) && !strcmp(which, "daemon")) {
        char dir[300];
        snprintf(dir, sizeof(dir), "%s", g_web.log_path);
        char *sl = strrchr(dir, '/');
        if (sl) *sl = 0;
        snprintf(dpath, sizeof(dpath), "%s/daemon.txt", dir);
        path = dpath;
    }
    /* 0.16.54: the size from the file itself -- the app's stat() gives a wrong st_size on the PS4 (see pkg.c), so
     * "since" was always refused, every refresh sent the whole log again and the page showed it 2, 3, 4 times */
    long size = 0;
    FILE *sf = fopen(path, "rb");
    if (sf) {
        if (fseek(sf, 0, SEEK_END) == 0) size = ftell(sf);
        fclose(sf);
    }
    if (size < 0) size = 0;
    long from = size > LOG_TAIL ? size - LOG_TAIL : 0;
    if (query_get(query, "since", since_s, sizeof(since_s))) {
        long since = atol(since_s);
        if (since >= 0 && since <= size) from = since;
        if (size - from > LOG_TAIL) from = size - LOG_TAIL;
    }
    size_t got = 0;
    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, from, SEEK_SET);
        got = fread(buf, 1, sizeof(buf), f);
        fclose(f);
    }
    /* 0.16.54: a tail that starts mid-file starts at the next whole line (the copied log began with "pp is open") */
    size_t skip = 0;
    if (from > 0 && from == size - LOG_TAIL && !query_get(query, "since", since_s, sizeof(since_s))) {
        while (skip < got && buf[skip] != '\n') skip++;
        if (skip < got) skip++;
        else skip = 0;
    }
    char extra[64];
    snprintf(extra, sizeof(extra), "X-Log-Offset: %ld\r\n", from + (long)got);
    respond(fd, 200, "text/plain; charset=utf-8", extra, buf + skip, got - skip);
}

/* The strings of a JSON array of strings, copied into one block; returns how many */
static int string_list(const char *arr, char ***out)
{
    const char *p = arr, *item;
    int n = 0;
    char **list = calloc(MAX_PATHS, sizeof(char *));
    if (!list) return 0;
    while (p && n < MAX_PATHS && (p = json_next(p, &item)) != NULL) {
        list[n] = malloc(FS_PATH_MAX);
        if (!list[n] || !json_str_at(item, list[n], FS_PATH_MAX)) {
            free(list[n]);
            break;
        }
        n++;
    }
    *out = list;
    return n;
}

static void free_list(char **list, int n)
{
    for (int i = 0; i < n; i++) free(list[i]);
    free(list);
}

/* The headers given with a link. Returns 1 with *opts set (NULL when none was given), or 0 with err set. */
static int read_opts(const char *body, const http_opts_t **opts, char *err, size_t errn)
{
    static http_opts_t o;
    static char v[sizeof(o.cookie) + 1];
    static const struct { const char *key; char *to; size_t size; } f[] = {
        { "cookie", o.cookie, sizeof(o.cookie) }, { "auth", o.auth, sizeof(o.auth) },
        { "referer", o.referer, sizeof(o.referer) }, { "agent", o.agent, sizeof(o.agent) },
    };
    memset(&o, 0, sizeof(o));
    *opts = NULL;
    for (int i = 0; i < 4; i++) {
        json_str(body, f[i].key, v, sizeof(v));
        if (strlen(v) >= f[i].size) {
            snprintf(err, errn, "the %s is too long", f[i].key);
            return 0;
        }
        snprintf(f[i].to, f[i].size, "%s", v);
        if (v[0]) *opts = &o;
    }
    return 1;
}

static void api_downloads(int fd, const char *method, const char *rest, const char *body)
{
    /* static: one request at a time, and a link can be long */
    static char url[HTTP_URL_MAX];
    char err[320] = "", dir[FS_PATH_MAX], name[256];
    const http_opts_t *opts;
    if (!rest[0]) {
        if (strcmp(method, "POST") != 0) {
            respond(fd, 400, "text/plain", NULL, "use POST", 8);
            return;
        }
        if (!json_str(body, "url", url, sizeof(url)) || !json_str(body, "dir", dir, sizeof(dir))) {
            log_line("web: download refused: the link or the folder is missing");
            respond_result(fd, 0, "url and dir are required");
            return;
        }
        json_str(body, "name", name, sizeof(name));
        int id = !read_opts(body, &opts, err, sizeof(err)) ? 0 :
                 dl_add(url, dir, name, (int)json_num(body, "connections", 0), json_bool(body, "insecure", !settings_verify_certs()), opts, err, sizeof(err));
        if (id) {
            char sha[80];
            if (json_str(body, "sha256", sha, sizeof(sha)) && sha[0]) dl_set_sha256(id, sha);
            if (json_bool(body, "after", 0)) {
                char pw[256] = "";
                json_str(body, "after_pw", pw, sizeof(pw));
                dl_set_after(id, json_bool(body, "after_del", 0), pw);
                volatile char *v = pw;
                for (size_t i = 0; i < sizeof(pw); i++) v[i] = 0;
            }
        }
        if (id < 0) {
            /* handed to the daemon: wait a moment for its answer, so a refusal (a USB folder that is gone,
             * a full queue...) reaches the page instead of the download just never showing up (0.16.19) */
            int real = 0, r = dl_wait_add_answer(4000, &real, err, sizeof(err));
            if (r == 0) id = 0;
            else if (r == 1 && real > 0) id = real;
        }
        if (!id) {
            /* 0.16.58: the reason in the log too, not only on the page (or in the extension) that asked */
            char where[300];
            http_url_for_log(url, where, sizeof(where));
            log_line("web: download refused (%s, to %s): %s", where, dir, err[0] ? err : "unknown error");
            jb_t b;
            jb_init(&b);
            jb_printf(&b, "{\"ok\":false,\"error\":");
            jb_str(&b, err);
            jb_printf(&b, "}");
            respond_json(fd, 400, &b);
            jb_free(&b);
            return;
        }
        jb_t b;
        jb_init(&b);
        /* A negative id means the daemon (not this process) owns the queue: it was only relayed to
         * the daemon's inbox, so there is no real id yet -- it will show up in the list shortly. */
        if (id > 0) jb_printf(&b, "{\"ok\":true,\"id\":%d}", id);
        else jb_printf(&b, "{\"ok\":true,\"pending\":true}");
        respond_json(fd, 200, &b);
        jb_free(&b);
        return;
    }
    if (!strcmp(rest, "clear")) {
        if (strcmp(method, "DELETE") != 0) {
            respond(fd, 400, "text/plain", NULL, "use DELETE", 10);
            return;
        }
        jb_t b;
        jb_init(&b);
        jb_printf(&b, "{\"ok\":true,\"cleared\":%d}", dl_clear_finished());
        respond_json(fd, 200, &b);
        jb_free(&b);
        return;
    }
    int id = atoi(rest);
    const char *action = strchr(rest, '/');
    if (!strcmp(method, "DELETE") && !action) {
        respond_result(fd, dl_remove(id), "no such download");
    } else if (strcmp(method, "POST") != 0 || !action) {
        respond(fd, 404, "text/plain", NULL, "not found", 9);
    } else if (!strcmp(action, "/pause")) {
        respond_result(fd, dl_pause(id), NULL);
    } else if (!strcmp(action, "/resume")) {
        respond_result(fd, dl_resume(id), NULL);
    } else if (!strcmp(action, "/conns")) {
        respond_result(fd, dl_set_conns(id, (int)json_num(body, "connections", 0)), "connections: 1 to 32");
    } else if (!strcmp(action, "/retry")) {
        char pass[128];
        int has_pass = json_get(body, "password") && json_str(body, "password", pass, sizeof(pass));
        respond_result(fd, dl_retry(id, json_get(body, "insecure") ? json_bool(body, "insecure", 0) : -1, has_pass ? pass : NULL), NULL);
        memset(pass, 0, sizeof(pass));
    } else if (!strcmp(action, "/url")) {
        int ok = json_str(body, "url", url, sizeof(url)) && read_opts(body, &opts, err, sizeof(err)) &&
                 dl_set_url(id, url, opts, 1, err, sizeof(err));
        respond_result(fd, ok, err[0] ? err : "url is required");
    } else {
        respond(fd, 404, "text/plain", NULL, "not found", 9);
    }
}

/* 0.16.13: with a daemon running, copy/move/delete go to it: the app is sandboxed and the console refuses
 * it files other programs made (EPERM). The page waits for the job whose "id" is the number sent back. */
/* A number for a job handed to the daemon: the page waits for the job with this "id" */
static long long next_job_tag(void)
{
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    static long long last;
    pthread_mutex_lock(&lock);
    long long tag = now_ms();
    if (tag <= last) tag = last + 1;
    last = tag;
    pthread_mutex_unlock(&lock);
    return tag;
}

static void respond_relayed_fileop(int fd, jb_t *b, const char *op, char **list, int n, const char *to)
{
    char err[320] = "";
    long long tag = next_job_tag();
    if (n <= 0) {
        respond_result(fd, 0, "nothing selected");
    } else if (!dl_relay_fileop(op, (const char *const *)list, n, to, tag, err, sizeof(err))) {
        respond_result(fd, 0, err);
    } else {
        jb_printf(b, "{\"ok\":true,\"daemon\":true,\"job\":%lld}", tag);
        respond_json(fd, 200, b);
    }
}

/* 0.16.35: a PKG on a USB/external drive is handed to the daemon too. 0.16.24 blocked it after two refusals
 * (0x80f00100, 0x80990015), but both were updates, and on 16/12 the daemon's same BGFT call installed Dragon
 * Ball FighterZ and its update straight from /mnt/usb0. Only the drives' own roots, no "..". */
static int external_pkg_path(const char *p)
{
    if (strstr(p, "/../") || strstr(p, "/./")) return 0;
    return (!strncmp(p, "/mnt/usb", 8) || !strncmp(p, "/mnt/ext", 8)) && isdigit((unsigned char)p[8]) && p[9] == '/';
}

static void api_fs(int fd, const char *method, const char *rest, const char *query, const char *body)
{
    char err[320] = "", path[FS_PATH_MAX], name[256], to[FS_PATH_MAX], op[16];
    jb_t b;
    jb_init(&b);
    if (!strcmp(rest, "roots")) {
        emit_roots(&b);
        respond_json(fd, 200, &b);
    } else if (!strcmp(rest, "list")) {
        char *ans = NULL;
        if (!query_get(query, "path", path, sizeof(path))) {
            respond_result(fd, 0, "path is required");
        } else if (fs_list_json(path, &b, err, sizeof(err))) {
            respond_json(fd, 200, &b);
        } else if (dl_is_passive() && (ans = dl_ask_daemon("list", path, 8000)) != NULL) {
            /* 0.16.14: the USB/external drives are outside the app's sandbox; the daemon reads them */
            respond(fd, strstr(ans, "\"ok\":false") ? 400 : 200, "application/json", NULL, ans, strlen(ans));
        } else {
            respond_result(fd, 0, err[0] ? err : "cannot open the folder");
        }
        free(ans);
    } else if (!strcmp(rest, "install-status")) {
        /* install.json is written by the daemon beside the log (same shared state dir). */
        char dir[300];
        snprintf(dir, sizeof(dir), "%s", g_web.log_path);
        char *sl = strrchr(dir, '/');
        if (sl) *sl = 0;
        char ipath[320];
        snprintf(ipath, sizeof(ipath), "%s/install.json", dir);
        FILE *f = fopen(ipath, "rb");
        if (!f) {
            respond(fd, 200, "application/json", NULL, "{\"state\":\"none\"}", 16);
        } else {
            char buf[1024];
            size_t n = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            respond(fd, 200, "application/json", NULL, buf, n);
        }
    } else if (strcmp(method, "POST") != 0) {
        respond(fd, 400, "text/plain", NULL, "use POST", 8);
    } else if (!strcmp(rest, "install-clear")) {
        /* Dismiss the last install result (install.json) from the Installs section. */
        char dir[300];
        snprintf(dir, sizeof(dir), "%s", g_web.log_path);
        char *sl = strrchr(dir, '/');
        if (sl) *sl = 0;
        char ipath[320];
        snprintf(ipath, sizeof(ipath), "%s/install.json", dir);
        unlink(ipath);
        respond_result(fd, 1, "");
    } else if (!strcmp(rest, "mkdir")) {
        /* 0.16.13: with a daemon, it makes the folder (the sandboxed app can get EPERM) */
        int ok = json_str(body, "path", path, sizeof(path)) &&
                 (dl_is_passive() ? dl_relay_fsop("mkdir", path, NULL, err, sizeof(err)) : fs_mkdir(path, err, sizeof(err)));
        respond_result(fd, ok, err[0] ? err : "path is required");
    } else if (!strcmp(rest, "rename")) {
        int ok = json_str(body, "path", path, sizeof(path)) && json_str(body, "name", name, sizeof(name)) &&
                 (dl_is_passive() ? dl_relay_fsop("rename", path, name, err, sizeof(err)) : fs_rename(path, name, err, sizeof(err)));
        respond_result(fd, ok, err[0] ? err : "path and name are required");
    } else if (!strcmp(rest, "paste")) {
        char **list = NULL;
        int n = string_list(json_get(body, "from"), &list);
        int valid = json_str(body, "op", op, sizeof(op)) && json_str(body, "to", to, sizeof(to)) &&
                    (!strcmp(op, "copy") || !strcmp(op, "move"));
        if (valid && dl_is_passive()) {
            respond_relayed_fileop(fd, &b, op, list, n, to);
        } else {
            int ok = valid && fs_paste(!strcmp(op, "move"), (const char *const *)list, n, to, err, sizeof(err));
            respond_result(fd, ok, err[0] ? err : "op, from and to are required");
        }
        free_list(list, n);
    } else if (!strcmp(rest, "delete")) {
        char **list = NULL;
        int n = string_list(json_get(body, "paths"), &list);
        if (dl_is_passive()) {
            respond_relayed_fileop(fd, &b, "delete", list, n, NULL);
        } else {
            int ok = fs_delete((const char *const *)list, n, err, sizeof(err));
            respond_result(fd, ok, err);
        }
        free_list(list, n);
    } else if (!strcmp(rest, "extract")) {
        char pw[256] = "", code[24] = "";
        json_str(body, "password", pw, sizeof(pw));
        int sub = json_bool(body, "subfolder", 1), del = json_bool(body, "delete", 0);
        if (!json_str(body, "path", path, sizeof(path)) || !json_str(body, "to", to, sizeof(to))) {
            respond_result(fd, 0, "path and to are required");
        } else if (dl_is_passive()) {
            /* 0.15.33 (experimental): the daemon owns the queue, so it runs the extraction too -- it
             * keeps going with the app closed and a game open. The password is asked here first,
             * since the daemon has no page to ask on (see daemon/README.md, item 9). */
            int sees = 0;
            {
                /* 0.16.14: an archive or a target on a USB/external drive is outside the app's sandbox: then
                 * the daemon checks it (a password question comes back as the job's need_password code) */
                char r1[FS_PATH_MAX], r2[FS_PATH_MAX];
                sees = fs_resolve(path, r1, sizeof(r1)) && fs_resolve(to, r2, sizeof(r2));
            }
            if (sees && !extract_check(path, to, pw, code, sizeof(code), err, sizeof(err))) {
                jb_printf(&b, "{\"ok\":false,\"code\":\"%s\",\"error\":", code);
                jb_str(&b, err[0] ? err : "the archive could not be opened");
                jb_printf(&b, "}");
                respond_json(fd, 409, &b);
            } else {
                /* the page follows the job with this number: an old result in fsjob.json is not taken for
                 * this one (0.16.22 -- the "password needed" of a USB archive never reached the page) */
                long long tag = next_job_tag();
                if (!dl_relay_extract(path, to, pw, sub, del, tag, err, sizeof(err))) {
                    respond_result(fd, 0, err);
                } else {
                    jb_printf(&b, "{\"ok\":true,\"daemon\":true,\"job\":%lld}", tag);
                    respond_json(fd, 200, &b);
                }
            }
        } else {
            respond_result(fd, extract_start(path, to, pw, sub, del, err, sizeof(err)), err);
        }
        memset(pw, 0, sizeof(pw));
    } else if (!strcmp(rest, "install")) {
        /* 0.15.40: only the daemon can install a PKG (it elevates authid and drives BGFT); the app
         * hands it over through the inbox, the same way it hands over an extraction. */
        if (!json_str(body, "path", path, sizeof(path))) {
            respond_result(fd, 0, "path is required");
        } else if (strncmp(path, "/data/", 6) && strncmp(path, "/user/data/", 11) && !external_pkg_path(path)) {
            respond_result(fd, 0, "a PKG is installed from /data or from a USB/external drive (/mnt/usbN, /mnt/extN)");
        } else if (dl_is_passive()) {
            if (!dl_relay_install(path, json_bool(body, "delete", 0), err, sizeof(err)))
                respond_result(fd, 0, err);
            else {
                jb_printf(&b, "{\"ok\":true,\"daemon\":true}");
                respond_json(fd, 200, &b);
            }
        } else {
            respond_result(fd, 0, "the background service (daemon) is not running, and only it can install. Open the app again; if it goes on, install with GoldHEN → Debug Settings → Package Installer");
        }
    } else if (!strcmp(rest, "job/cancel")) {
        /* When a daemon owns the queue it also runs the file job, so the cancel must reach it; the app's
         * own fs_job_cancel() would only stop a job running in the app (none, in passive mode). */
        if (dl_is_passive()) dl_relay_job_cancel();
        else fs_job_cancel();
        respond_result(fd, 1, NULL);
    } else {
        respond(fd, 404, "text/plain", NULL, "not found", 9);
    }
    jb_free(&b);
}

static void api_torbox(int fd, const char *method, const char *rest, const char *body)
{
    static char magnet[4096];
    char err[320] = "", dir[FS_PATH_MAX], key[256] = "";
    if (!rest[0] && !strcmp(method, "POST")) {
        int ok = (json_str(body, "link", magnet, sizeof(magnet)) || json_str(body, "magnet", magnet, sizeof(magnet))) && json_str(body, "dir", dir, sizeof(dir));
        int id = ok ? tb_add(magnet, dir, (int)json_num(body, "connections", 0), err, sizeof(err)) : 0;
        if (id && json_bool(body, "after", 0)) {
            char pw[256] = "";
            json_str(body, "after_pw", pw, sizeof(pw));
            tb_set_after(id, json_bool(body, "after_del", 0), pw);
            volatile char *v = pw;
            for (size_t i = 0; i < sizeof(pw); i++) v[i] = 0;
        }
        respond_result(fd, id != 0, err[0] ? err : "link and dir are required");
        memset(magnet, 0, sizeof(magnet));
    } else if (!strcmp(rest, "/key") && !strcmp(method, "POST")) {
        int ok = json_str(body, "key", key, sizeof(key));
        if (ok && !key[0]) settings_set_torbox_key("");
        else if (ok && (ok = tb_check_key(key, err, sizeof(err))) != 0) settings_set_torbox_key(key);
        respond_result(fd, ok, err[0] ? err : "key is required");
        memset(key, 0, sizeof(key));
    } else if (!strcmp(rest, "/hosts") && !strcmp(method, "GET")) {
        jb_t b;
        jb_init(&b);
        tb_hosts_json(&b);
        respond_json(fd, b.failed ? 500 : 200, &b);
        jb_free(&b);
    } else if (!strcmp(rest, "/pick") && !strcmp(method, "POST")) {
        static int ids[TB_MAX_FILES];
        int n = 0;
        const char *item;
        const char *p = json_get(body, "files");
        if (p && *p != '[') p = NULL;
        while (p && n < TB_MAX_FILES && (p = json_next(p, &item)) != NULL) ids[n++] = atoi(item);
        respond_result(fd, tb_pick((int)json_num(body, "id", 0), ids, n, err, sizeof(err)), err);
    } else if (rest[0] == '/' && !strcmp(method, "DELETE")) {
        respond_result(fd, tb_remove(atoi(rest + 1)), "no such magnet link");
    } else {
        respond(fd, 404, "text/plain", NULL, "not found", 9);
    }
}

/* Reads the request: head, then a body of Content-Length bytes. Returns the head length or 0. */
static unsigned long long g_clen;  /* Content-Length of the request read last (an upload may be bigger than memory) */
static size_t g_pre;               /* bytes of the body that came in with the head */
static char g_prebuf[HEAD_MAX];    /* ... and those bytes */

static size_t read_request(int fd, char *head, char **body)
{
    size_t n = 0;
    char *end = NULL;
    struct pollfd p = { fd, POLLIN, 0 };
    *body = NULL;
    while (n < HEAD_MAX - 1 && poll(&p, 1, 3000) > 0) {
        ssize_t r = read(fd, head + n, HEAD_MAX - 1 - n);
        if (r <= 0) break;
        n += (size_t)r;
        head[n] = 0;
        if ((end = strstr(head, "\r\n\r\n")) != NULL) break;
    }
    if (!end) return 0;
    size_t head_len = (size_t)(end - head) + 4, have = n - head_len, len = 0;
    for (char *h = head; h < end; h = strstr(h, "\r\n") + 2)
        if (!strncasecmp(h, "Content-Length:", 15)) {
            len = (size_t)strtoul(h + 15, NULL, 10);
            break;
        }
    g_clen = 0;
    g_pre = 0;
    if (!strncmp(head, "PUT /api/upload?", 16)) {
        /* a file: its bytes are not read here, the upload's own thread streams them to the drive */
        for (char *h = head; h < end; h = strstr(h, "\r\n") + 2)
            if (!strncasecmp(h, "Content-Length:", 15)) g_clen = strtoull(h + 15, NULL, 10);
        g_pre = have < sizeof(g_prebuf) ? have : sizeof(g_prebuf);
        memcpy(g_prebuf, head + head_len, g_pre);
        head[head_len] = 0;
        *body = malloc(1);
        if (!*body) return 0;
        (*body)[0] = 0;
        return head_len;
    }
    if (len > BODY_MAX) len = BODY_MAX;
    *body = malloc(len + 1);
    if (!*body) return 0;
    if (have > len) have = len;
    memcpy(*body, head + head_len, have);
    while (have < len && poll(&p, 1, 3000) > 0) {
        ssize_t r = read(fd, *body + have, len - have);
        if (r <= 0) break;
        have += (size_t)r;
    }
    (*body)[have] = 0;
    head[head_len] = 0;
    return head_len;
}

/* The API can delete files, so only our own page may call it. A request another site's page makes
 * carries that site's Origin. The host must be an address or localhost, so that a name pointed at
 * the console (DNS rebinding) is not taken for our page. */
static int from_our_page(const char *head)
{
    char host[128], origin[160], ours[160];
    size_t len = strlen(head);
    if (!http_header(head, len, "Host", host, sizeof(host)) || !host[0]) return 0;
    if (host[strspn(host, "0123456789.:")] != 0 && strcmp(host, "localhost") != 0 &&
        strncmp(host, "localhost:", 10) != 0)
        return 0;
    if (!http_header(head, len, "Origin", origin, sizeof(origin))) return 1;
    /* the browser extension of this project sends its downloads from an origin of its own, which no web page can
     * pretend to have; the TV code still has to be right */
    if (!strncmp(origin, "chrome-extension://", 19)) return 1;
    snprintf(ours, sizeof(ours), "http://%s", host);
    return strcasecmp(origin, ours) == 0;
}

/* "Authorization: Basic ..." carries user:password in base64; the user name is not looked at */
static int password_given(const char *head, char *pass, size_t n)
{
    char auth[400];
    if (!http_header(head, strlen(head), "Authorization", auth, sizeof(auth)) || strncasecmp(auth, "Basic ", 6)) return 0;
    unsigned acc = 0;
    int bits = 0;
    char plain[300];
    size_t k = 0;
    for (const char *c = auth + 6; *c && *c != '='; c++) {
        const char *al = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        const char *at = strchr(al, *c);
        if (!at || !*c) continue;
        acc = (acc << 6) | (unsigned)(at - al);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (k + 1 < sizeof(plain)) plain[k++] = (char)((acc >> bits) & 0xff);
        }
    }
    plain[k] = 0;
    char *colon = strchr(plain, ':');
    if (!colon) return 0;
    snprintf(pass, n, "%s", colon + 1);
    return 1;
}

/* ---------------------------------------------------------------- uploads from the PC
 * PUT /api/upload?dir=<folder>&name=<file> with the file as the body. It goes into <name>.ps4dm-part and takes its name when
 * all Content-Length bytes have come, so an upload that stops halfway never leaves a file that looks whole. */
#define UPLOAD_MAX_AT_ONCE 2
#define UPLOAD_CHUNK (256 * 1024)
#define UPLOAD_IDLE_MS 20000
#define PART_SUFFIX ".ps4dm-part"

typedef struct {
    int fd;
    unsigned long long clen;
    char dir[FS_PATH_MAX], name[256];
    size_t pre_len;
    char pre[HEAD_MAX];
} upload_t;

static int g_uploads;

static int upload_name_ok(const char *n)
{
    size_t len = strlen(n);
    if (len == 0 || len > 200 || n[0] == '.') return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)n[i];
        if (c < 32 || c == 127 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return 0;
    }
    return 1;
}

static void *upload_main(void *arg)
{
    upload_t *u = arg;
    char folder[FS_PATH_MAX], final[FS_PATH_MAX + 256] = "", part[FS_PATH_MAX + 300] = "", err[160] = "", *buf = NULL;
    unsigned long long got = 0;
    int out = -1, ok = 0;
    long long tag = 0; /* != 0: received in a staging folder on /data, then moved by the daemon (0.16.18) */
    struct stat st;
    if (!fs_resolve(u->dir, folder, sizeof(folder)) || stat(folder, &st) != 0) {
        /* A USB/external drive is outside the app's sandbox: it cannot write there. With a daemon running, the
         * file comes into <state>/uploads/<n>/ first and the daemon moves it to the drive afterwards (a copy
         * between drives, then the original is removed) -- the page follows that move as a file job. */
        if (!dl_is_passive() || u->dir[0] != '/' || strstr(u->dir, "/..")) {
            snprintf(err, sizeof(err), "that folder does not exist");
            goto done;
        }
        char root[320];
        snprintf(root, sizeof(root), "%s", g_web.log_path);
        char *sl = strrchr(root, '/');
        if (sl) *sl = 0;
        snprintf(sl ? sl : root + strlen(root), sizeof(root) - strlen(root), "/uploads");
        mkdir(root, 0777);
        /* staging folders the daemon already emptied (rmdir only removes empty ones) */
        DIR *dp = opendir(root);
        struct dirent *e;
        while (dp && (e = readdir(dp)) != NULL) {
            if (e->d_name[0] == '.') continue;
            char old[FS_PATH_MAX + 64];
            snprintf(old, sizeof(old), "%s/%s", root, e->d_name);
            rmdir(old);
        }
        if (dp) closedir(dp);
        tag = next_job_tag();
        snprintf(folder, sizeof(folder), "%s/%lld", root, tag);
        if (mkdir(folder, 0777) != 0) {
            snprintf(err, sizeof(err), "cannot prepare the hand-over to the drive (%s)", strerror(errno));
            goto done;
        }
        log_line("upload: %s is outside the app's sandbox: receiving into %s, the daemon moves it", u->dir, folder);
    }
    if (!upload_name_ok(u->name)) {
        snprintf(err, sizeof(err), "that file name is not allowed");
        goto done;
    }
    /* a name that is taken gets " (1)", " (2)" ... before its extension */
    {
        char stem[256], ext[256] = "";
        snprintf(stem, sizeof(stem), "%s", u->name);
        char *dot = strrchr(stem, '.');
        if (dot && dot != stem) {
            snprintf(ext, sizeof(ext), "%s", dot);
            *dot = 0;
        }
        snprintf(final, sizeof(final), "%s/%s", folder, u->name);
        for (int k = 1; k < 1000 && access(final, F_OK) == 0; k++) snprintf(final, sizeof(final), "%s/%s (%d)%s", folder, stem, k, ext);
        if (access(final, F_OK) == 0) {
            snprintf(err, sizeof(err), "too many files with that name");
            goto done;
        }
    }
    snprintf(part, sizeof(part), "%s" PART_SUFFIX, final);
    out = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    buf = malloc(UPLOAD_CHUNK);
    if (out < 0 || !buf) {
        snprintf(err, sizeof(err), "cannot write there (%s)", out < 0 ? strerror(errno) : "no memory");
        goto done;
    }
    log_line("upload: %s, %llu bytes", final, u->clen);
    if (u->pre_len > 0) {
        size_t take = u->pre_len > u->clen ? (size_t)u->clen : u->pre_len;
        if (write(out, u->pre, take) != (ssize_t)take) {
            snprintf(err, sizeof(err), "writing failed (%s)", strerror(errno));
            goto done;
        }
        got = take;
    }
    while (got < u->clen) {
        struct pollfd p = { u->fd, POLLIN, 0 };
        if (poll(&p, 1, UPLOAD_IDLE_MS) <= 0) {
            snprintf(err, sizeof(err), "the upload stopped coming");
            goto done;
        }
        size_t want = u->clen - got < UPLOAD_CHUNK ? (size_t)(u->clen - got) : UPLOAD_CHUNK;
        ssize_t r = read(u->fd, buf, want);
        if (r <= 0) {
            snprintf(err, sizeof(err), "the connection closed after %llu of %llu bytes", got, u->clen);
            goto done;
        }
        for (ssize_t off = 0; off < r;) {
            ssize_t w = write(out, buf + off, (size_t)(r - off));
            if (w <= 0) {
                snprintf(err, sizeof(err), "writing failed (%s)", strerror(errno));
                goto done;
            }
            off += w;
        }
        got += (unsigned long long)r;
    }
    if (close(out) != 0) {
        out = -1;
        snprintf(err, sizeof(err), "writing failed (%s)", strerror(errno));
        goto done;
    }
    out = -1;
    if (rename(part, final) != 0) {
        snprintf(err, sizeof(err), "could not name the file (%s)", strerror(errno));
        goto done;
    }
    if (tag) {
        const char *one[1] = { final };
        char rerr[192] = "";
        if (!dl_relay_fileop("move", one, 1, u->dir, tag, rerr, sizeof(rerr))) {
            snprintf(err, sizeof(err), "received, but could not hand it to the daemon (%s)", rerr);
            unlink(final);
            rmdir(folder);
            goto done;
        }
    }
    ok = 1;
done:
    if (out >= 0) close(out);
    if (!ok && part[0] && access(part, F_OK) == 0) unlink(part);
    free(buf);
    {
        jb_t b;
        jb_init(&b);
        if (ok) {
            const char *base = strrchr(final, '/');
            jb_printf(&b, "{\"ok\":true,\"name\":");
            jb_str(&b, base ? base + 1 : final);
            jb_printf(&b, ",\"size\":%llu", got);
            if (tag) jb_printf(&b, ",\"daemon\":true,\"job\":%lld", tag);
            jb_printf(&b, "}");
            log_line("upload: %s done%s", final, tag ? ", handed to the daemon" : "");
        } else {
            jb_printf(&b, "{\"ok\":false,\"error\":");
            jb_str(&b, err);
            jb_printf(&b, "}");
            log_line("upload: failed: %s", err);
        }
        respond_json(u->fd, ok ? 200 : 409, &b);
        jb_free(&b);
    }
    close(u->fd);
    __atomic_fetch_sub(&g_uploads, 1, __ATOMIC_RELAXED);
    free(u);
    return NULL;
}

/* Starts the thread that takes the file. Returns 1 when the thread owns the connection from now on. */
static int upload_start(int fd, const char *query)
{
    pthread_t th;
    char dir[FS_PATH_MAX], name[256];
    if (!query_get(query, "dir", dir, sizeof(dir)) || !query_get(query, "name", name, sizeof(name))) {
        respond(fd, 400, "application/json", NULL, "{\"ok\":false,\"error\":\"dir and name are required\"}", 52);
        return 0;
    }
    if (__atomic_load_n(&g_uploads, __ATOMIC_RELAXED) >= UPLOAD_MAX_AT_ONCE) {
        respond(fd, 429, "application/json", NULL, "{\"ok\":false,\"error\":\"two uploads are already running\"}", 54);
        return 0;
    }
    upload_t *u = calloc(1, sizeof(*u));
    if (!u) return 0;
    u->fd = fd;
    u->clen = g_clen;
    u->pre_len = g_pre < sizeof(u->pre) ? g_pre : sizeof(u->pre);
    memcpy(u->pre, g_prebuf, u->pre_len);
    snprintf(u->dir, sizeof(u->dir), "%s", dir);
    snprintf(u->name, sizeof(u->name), "%s", name);
    __atomic_fetch_add(&g_uploads, 1, __ATOMIC_RELAXED);
    if (!thread_start(&th, upload_main, u, "upload")) {
        __atomic_fetch_sub(&g_uploads, 1, __ATOMIC_RELAXED);
        free(u);
        return 0;
    }
    pthread_detach(th);
    return 1;
}

static int handle(int fd)
{
    static char head[HEAD_MAX];
    char *body = NULL;
    if (!read_request(fd, head, &body)) {
        free(body);
        return 0;
    }
    int handed = 0; /* 1 when a thread took the connection (an upload) */
    char method[8], target[2048];
    if (sscanf(head, "%7s %2047s", method, target) != 2) {
        respond(fd, 400, "text/plain", NULL, "bad request", 11);
        free(body);
        return 0;
    }
    static char none[1];
    char *query = strchr(target, '?');
    if (query) *query++ = 0;
    else query = none;
    if (strcmp(method, "GET") != 0) log_line("web: %s %s", method, target);

    /* The page itself holds nothing private: it shows its own code box. Everything under /api/ needs the TV's code. */
    if (settings_guard_on() && !strncmp(target, "/api/", 5)) {
        char given[200] = "";
        if (!password_given(head, given, sizeof(given)) || !settings_code_ok(given)) {
            /* 0.16.58: said in the log (not the code itself), at most every 30 s: the PC extension keeps the code of
             * an earlier start, and its add was refused without a trace (22/12, 00:43) */
            static long long said_at;
            long long now = now_ms();
            if (strcmp(method, "GET") != 0 && now - said_at > 30000) {
                said_at = now;
                log_line("web: %s %s refused: %s TV code (it changes at each start of the app: the PC extension needs the new one)",
                         method, target, given[0] ? "wrong" : "no");
            }
            respond(fd, 401, "text/plain", NULL, "password needed", 15);
            memset(given, 0, sizeof(given));
            free(body);
            return 0;
        }
        memset(given, 0, sizeof(given));
    }

    if (!strncmp(target, "/api/", 5) && !from_our_page(head)) {
        log_line("web: %s %s refused: not from our page", method, target);
        respond(fd, 403, "text/plain", NULL, "only the page itself may use the API", 36);
    } else if (!strcmp(method, "PUT") && !strcmp(target, "/api/upload")) {
        handed = upload_start(fd, query);
    } else if (!strcmp(target, "/") || !strcmp(target, "/index.html")) {
        respond(fd, 200, "text/html; charset=utf-8", NULL, HTML_INDEX, HTML_INDEX_LEN);
    } else if (!strcmp(target, "/ping")) {
        respond(fd, 200, "text/plain", "Access-Control-Allow-Origin: *\r\n", "ps4dm-ok", 8);
    } else if (!strcmp(target, "/api/state")) {
        send_state(fd, head);
    } else if (!strcmp(target, "/api/errtr")) { /* the error messages' table, for the page's language (0.16.52) */
        jb_t b;
        jb_init(&b);
        err_tr_json(&b);
        respond_json(fd, 200, &b);
        jb_free(&b);
    } else if (!strcmp(target, "/api/log") && !strcmp(method, "DELETE")) { /* "Clear log" (0.16.59): this app's and the service's */
        log_clear();
        log_line("web: log cleared by the person, on the page");
        respond_result(fd, dl_clear_daemon_log(), "could not reach the daemon's inbox");
    } else if (!strcmp(target, "/api/log")) {
        send_log(fd, query);
    } else if (!strcmp(target, "/api/info")) {
        send_info(fd);
    } else if (!strncmp(target, "/api/downloads", 14) && (target[14] == 0 || target[14] == '/')) {
        api_downloads(fd, method, target[14] ? target + 15 : "", body);
    } else if (!strcmp(target, "/api/history") && !strcmp(method, "DELETE")) { /* the "Clear history" button (0.16.54) */
        log_line("web: history cleared (%d record(s)); the files stay", history_clear());
        respond_result(fd, 1, "");
    } else if (!strcmp(target, "/api/extractions") && !strcmp(method, "DELETE")) {
        log_line("web: extraction history cleared (%d record(s)); the files stay", exhist_clear());
        respond_result(fd, 1, "");
    } else if (!strcmp(target, "/api/history")) {
        jb_t b;
        jb_init(&b);
        history_json(&b);
        respond_json(fd, 200, &b);
        jb_free(&b);
    } else if (!strncmp(target, "/api/history/", 13) && !strcmp(method, "DELETE")) {
        respond_result(fd, history_remove(atoi(target + 13)), "no such record");
    } else if (!strcmp(target, "/api/extractions")) {
        jb_t b;
        jb_init(&b);
        exhist_json(&b);
        respond_json(fd, 200, &b);
        jb_free(&b);
    } else if (!strcmp(target, "/api/pkg/list")) {
        /* 0.16.14: with a daemon, it searches (it also sees the USB/external drives); the app's own search
         * is the fallback */
        char *ans = dl_is_passive() ? dl_ask_daemon("pkglist", NULL, 20000) : NULL;
        if (ans) {
            respond(fd, 200, "application/json", NULL, ans, strlen(ans));
            free(ans);
        } else {
            jb_t b;
            jb_init(&b);
            pkg_list_json(&b);
            respond_json(fd, 200, &b);
            jb_free(&b);
        }
    } else if (!strcmp(target, "/api/pkg/icon")) {
        /* a PKG's icon from the cache the search fills (pkg.c): ?f=<16 hex>.png only, nothing else is served */
        char f[40] = "";
        int ok = query_get(query, "f", f, sizeof(f)) && strlen(f) == 20 && !strcmp(f + 16, ".png") && pkg_icon_dir()[0];
        for (int i = 0; ok && i < 16; i++) ok = isxdigit((unsigned char)f[i]) != 0;
        char full[FS_PATH_MAX + 48];
        FILE *ic = NULL;
        if (ok) {
            snprintf(full, sizeof(full), "%s/%s", pkg_icon_dir(), f);
            ic = fopen(full, "rb");
        }
        unsigned char *img = NULL;
        size_t len = 0;
        if (ic) {
            img = malloc(1024 * 1024);
            if (img) len = fread(img, 1, 1024 * 1024, ic);
            fclose(ic);
        }
        if (img && len > 8) respond(fd, 200, "image/png", NULL, img, len);
        else respond(fd, 404, "text/plain", NULL, "no icon", 7);
        free(img);
    } else if (!strcmp(target, "/api/pkg/meta")) {
        char path[FS_PATH_MAX];
        jb_t b;
        jb_init(&b);
        char *ans = NULL;
        if (query_get(query, "path", path, sizeof(path))) {
            pkg_meta_json(path, &b);
            /* a PKG on a USB/external drive: only the daemon can read it */
            if (b.buf && strstr(b.buf, "\"error\"") && dl_is_passive()) ans = dl_ask_daemon("pkgmeta", path, 8000);
        } else {
            jb_printf(&b, "{\"error\":\"no path\"}");
        }
        if (ans) respond(fd, 200, "application/json", NULL, ans, strlen(ans));
        else respond_json(fd, 200, &b);
        free(ans);
        jb_free(&b);
    } else if (!strncmp(target, "/api/extractions/", 17) && !strcmp(method, "DELETE")) {
        respond_result(fd, exhist_remove(atoi(target + 17)), "no such record");
    } else if (!strncmp(target, "/api/torbox", 11) && (target[11] == 0 || target[11] == '/')) {
        api_torbox(fd, method, target + 11, body);
    } else if (!strncmp(target, "/api/fs/", 8)) {
        api_fs(fd, method, target + 8, query, body);
    } else if (!strcmp(target, "/api/linkcheck")) {
        /* 0.16.54: the link box checks a pasted link by itself (POST starts it, GET reads it) */
        if (!strcmp(method, "POST")) {
            char u[HTTP_URL_MAX];
            u[0] = 0;
            json_str(body, "url", u, sizeof(u));
            respond_result(fd, dl_linkcheck_start(u), "not a link");
        } else {
            jb_t b;
            jb_init(&b);
            dl_linkcheck_json(&b);
            respond_json(fd, 200, &b);
            jb_free(&b);
        }
    } else if (!strcmp(target, "/api/lang") && !strcmp(method, "POST")) {
        /* 0.16.54: the page's PT/EN/TR switch also sets the TV and the notifications */
        char code[8] = "";
        json_str(body, "lang", code, sizeof(code));
        int ok = ui_lang_set(code);
        if (ok) log_line("web: language set to %s (now %s)", code, ui_lang_code());
        respond_result(fd, ok, "lang must be pt, en, tr or auto");
    } else if (!strcmp(target, "/api/settings") && !strcmp(method, "POST")) {
        int ok = json_get(body, "limit") != NULL;
        if (ok) settings_set_limit(json_num(body, "limit", 0));
        if (json_get(body, "parallel") || json_get(body, "sched_on") || json_get(body, "sched_from") || json_get(body, "sched_to") ||
            json_get(body, "tz") || json_get(body, "trash") || json_get(body, "tb_auto") || json_get(body, "conns")) {
            settings_apply(body);
            ok = 1;
        }
        respond_result(fd, ok, "nothing to change");
    } else if (!strcmp(target, "/api/settings/export")) {
        jb_t b;
        jb_init(&b);
        settings_export(&b);
        respond_json(fd, 200, &b);
        jb_free(&b);
    } else if (!strcmp(target, "/api/settings/import") && !strcmp(method, "POST")) {
        int n = settings_import(body);
        respond_result(fd, n >= 0, "this is not a settings file");
    } else if (!strcmp(target, "/api/favorites") && !strcmp(method, "POST")) {
        char path[FS_PATH_MAX], err[192] = "";
        int ok = json_str(body, "path", path, sizeof(path)) && settings_favorite(path, json_bool(body, "on", 1), err, sizeof(err));
        respond_result(fd, ok, err[0] ? err : "path is required");
    } else if (!strcmp(target, "/api/verify") && !strcmp(method, "POST")) {
        int ok = json_get(body, "on") != NULL;
        if (ok) settings_set_verify_certs(json_bool(body, "on", 0));
        respond_result(fd, ok, "on is required");
    } else if (!strcmp(target, "/api/guard") && !strcmp(method, "POST")) {
        int ok = json_get(body, "on") != NULL;
        if (ok) settings_set_guard(json_bool(body, "on", 1));
        respond_result(fd, ok, "on is required");
    } else if (!strcmp(target, "/api/daemon/load") && !strcmp(method, "POST")) {
        char err[320] = "";
        int ok = dl_self_load_daemon_now(err, sizeof(err)); /* first: it fills in the message */
        respond_result(fd, ok, err[0] ? err : "could not load a daemon");
    } else if (!strcmp(target, "/api/send-report") && !strcmp(method, "POST")) {
        /* 0.16.55: "Send report" through the PS4's own internet. The page tries this first: a browser's ad or
         * privacy blocker (seen on Kelvin's Edge, 19/12) or a phone with no route out cannot stop it. The page
         * builds and cleans the report; this only hands it to the relay. */
        static char out[1024];
        char err[256] = "";
        int status = 0;
        size_t len = body ? strlen(body) : 0;
        if (!len || len > 200 * 1024) {
            respond_result(fd, 0, "report missing or too big");
        } else if (http_call("POST", PSDM_REPORT_URL, 0, NULL, "text/plain", body, len, out, sizeof(out), &status, err, sizeof(err))) {
            log_line("web: report sent through the PS4 (relay answered HTTP %d)", status);
            respond(fd, status == 200 ? 200 : 502, "application/json", NULL, out, strlen(out));
        } else {
            log_line("web: report could not reach the relay: %s", err);
            respond_result(fd, 0, err[0] ? err : "no answer");
        }
    } else if (!strcmp(target, "/api/update/check") && !strcmp(method, "POST")) {
        upd_check_now();
        respond_result(fd, 1, NULL);
    } else if (!strcmp(target, "/api/update/download") && !strcmp(method, "POST")) {
        char err[256] = "";
        int ok = upd_download(err, sizeof(err)); /* first: the message is only filled in by the call */
        respond_result(fd, ok, err[0] ? err : "could not start the download");
    } else if (!strcmp(target, "/api/update/install") && !strcmp(method, "POST")) {
        char err[256] = "";
        int ok = upd_install(err, sizeof(err)); /* first: the message is only filled in by the call */
        respond_result(fd, ok, err[0] ? err : "could not start the install");
    } else if (!strcmp(target, "/api/exit") && !strcmp(method, "POST")) {
        g_web.exit_asked = 1;
        respond_result(fd, 1, NULL);
    } else {
        respond(fd, 404, "text/plain", NULL, "not found", 9);
    }
    free(body);
    return handed;
}

static int open_listener(int quiet)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons((uint16_t)g_web.port);
    sin.sin_addr.s_addr = htonl(INADDR_ANY);
    int bound = 0;
    for (int tries = 0; tries < 20 && !bound; tries++) {
        bound = bind(fd, (struct sockaddr *)&sin, sizeof(sin)) == 0;
        if (!bound) usleep(250000);  /* a copy being replaced still holds the port */
    }
    if (!bound || listen(fd, 16) != 0) {
        if (!quiet) log_line("web: cannot listen on port %d (%s)", g_web.port, strerror(errno));
        close(fd);
        return -1;
    }
    return fd;
}

static void *server(void *arg)
{
    (void)arg;
    while (g_web.running) {
        struct pollfd p = { g_web.fd, POLLIN, 0 };
        int r = poll(&p, 1, 500);
        if (r == 0) continue;
        int c = r > 0 ? accept(g_web.fd, NULL, NULL) : -1;
        if (c < 0) {
            if (errno == EINTR || errno == EAGAIN) continue;
            /* Rest mode closes the payload's sockets: OmniPad's dashboard stayed refused after the
             * console woke until the socket was opened again (PS4, 27 Oct) */
            log_line("web: listening socket lost (%s), reopening", strerror(errno));
            close(g_web.fd);
            g_web.fd = -1;
            while (g_web.running && g_web.fd < 0) {
                sleep_ms(1000);
                g_web.fd = open_listener(1);
            }
            if (g_web.fd >= 0) log_line("web: listening again on port %d", g_web.port);
            continue;
        }
        if (!handle(c)) close(c);
    }
    return NULL;
}

int web_init(int port, const char *log_path)
{
    g_web.port = port;
    snprintf(g_web.log_path, sizeof(g_web.log_path), "%s", log_path);
    g_web.fd = open_listener(0);
    if (g_web.fd < 0) return 0;
    g_web.started = now_ms();
    g_web.running = 1;
    if (!thread_start(&g_web.thread, server, NULL, "web")) {
        g_web.running = 0;
        close(g_web.fd);
        return 0;
    }
    log_line("web: page on port %d", port);
    return 1;
}

int web_exit_requested(void)
{
    return g_web.exit_asked;
}

void web_cleanup(void)
{
    if (!g_web.running) return;
    g_web.running = 0;
    pthread_join(g_web.thread, NULL);
    if (g_web.fd >= 0) close(g_web.fd);
    g_web.fd = -1;
}
