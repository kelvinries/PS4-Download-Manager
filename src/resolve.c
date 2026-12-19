#include "bigmem.h"
#include "resolve.h"
#include "http.h"
#include "crypt.h"
#include "json.h"
#include "log.h"
#include "util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* MediaFire's page is 317 KB and the button is near its end (2 Dec) */
#define PAGE_MAX_BYTES (2 * 1024 * 1024)

/* Splits url: its host in lower case without "www.", and where its path starts. Returns 0 for a
 * URL of another kind. */
/* 0.16.54: why a site's page did not give the file, in words the page can show (the link check, a failed
 * download): kept per thread, copied into resolve_info_t.why by resolve_link_info */
static __thread char t_why[192];
static void set_why(const char *why)
{
    snprintf(t_why, sizeof(t_why), "%s", why ? why : "");
}

static int split(const char *url, char *host, size_t n, const char **path)
{
    const char *s = !strncasecmp(url, "https://", 8) ? url + 8 : !strncasecmp(url, "http://", 7) ? url + 7 : NULL;
    if (!s) return 0;
    if (!strncasecmp(s, "www.", 4)) s += 4;
    size_t len = strcspn(s, "/?#");
    if (len == 0 || len >= n) return 0;
    for (size_t i = 0; i < len; i++) host[i] = (char)tolower((unsigned char)s[i]);
    host[len] = 0;
    *path = s + len;
    return 1;
}

static int ends_with(const char *s, const char *end)
{
    size_t a = strlen(s), b = strlen(end);
    return a >= b && !strcmp(s + a - b, end);
}

/* The id at p: letters, digits, '-' and '_' */
static int take_id(const char *p, char *out, size_t n)
{
    size_t k = 0;
    while (isalnum((unsigned char)p[k]) || p[k] == '-' || p[k] == '_') k++;
    if (k == 0 || k >= n) return 0;
    snprintf(out, n, "%.*s", (int)k, p);
    return 1;
}

/* The value of key in the query of path */
static int query_id(const char *path, const char *key, char *out, size_t n)
{
    size_t klen = strlen(key);
    const char *p = strchr(path, '?');
    while (p) {
        p++;
        if (!strncmp(p, key, klen) && p[klen] == '=') return take_id(p + klen + 1, out, n);
        p = strchr(p, '&');
    }
    return 0;
}

static int fits(int k, size_t n)
{
    return k > 0 && (size_t)k < n;
}

static int drive(const char *path, char *out, size_t n)
{
    char id[128], key[128] = "";
    const char *p;
    int found = 0;
    if (!strncmp(path, "/file/", 6) && (p = strstr(path, "/d/")) != NULL) found = take_id(p + 3, id, sizeof(id));
    else if (!strncmp(path, "/open", 5) || !strncmp(path, "/uc", 3)) found = query_id(path, "id", id, sizeof(id));
    if (!found) return 0;
    query_id(path, "resourcekey", key, sizeof(key));
    return fits(snprintf(out, n, "https://drive.usercontent.google.com/download?id=%s&export=download&confirm=t%s%s", id,
                         key[0] ? "&resourcekey=" : "", key), n);
}

/* The same link with dl=1, which sends the file and not the page */
static int dropbox(const char *url, const char *path, char *out, size_t n)
{
    if (strncmp(path, "/s/", 3) && strncmp(path, "/scl/", 5) && strncmp(path, "/sh/", 4)) return 0;
    size_t len = strcspn(url, "#"), base = strcspn(url, "?#"), o;
    if (base >= n) return 0;
    memcpy(out, url, base);
    o = base;
    char sep = '?';
    for (size_t i = base; i < len;) {
        const char *arg = url + i + 1;
        size_t k = strcspn(arg, "&#");
        if (k > 0 && strncmp(arg, "dl=", 3) && strncmp(arg, "raw=", 4)) {
            if (o + k + 1 >= n) return 0;
            out[o++] = sep;
            memcpy(out + o, arg, k);
            o += k;
            sep = '&';
        }
        i += k + 1;
    }
    return fits(snprintf(out + o, n - o, "%cdl=1", sep), n - o);
}

/* /owner/repo/blob/branch/file: /raw/ is GitHub's own link to the file, also for LFS */
static int github(const char *path, char *out, size_t n)
{
    const char *p = path[0] == '/' ? strchr(path + 1, '/') : NULL;
    if (p) p = strchr(p + 1, '/');
    if (!p || strncmp(p, "/blob/", 6)) return 0;
    return fits(snprintf(out, n, "https://github.com%.*s/raw/%.*s", (int)(p - path), path, (int)strcspn(p + 6, "?#"), p + 6), n);
}

int resolve_rewrite(const char *url, char *out, size_t n)
{
    char host[128], id[128];
    const char *path;
    if (!split(url, host, sizeof(host), &path)) return 0;
    if (!strcmp(host, "pixeldrain.com") && !strncmp(path, "/u/", 3) && take_id(path + 3, id, sizeof(id)))
        return fits(snprintf(out, n, "https://pixeldrain.com/api/file/%s?download", id), n);
    if (!strcmp(host, "drive.google.com") || !strcmp(host, "docs.google.com")) return drive(path, out, n);
    if (!strcmp(host, "dropbox.com")) return dropbox(url, path, out, n);
    if (!strcmp(host, "github.com")) return github(path, out, n);
    return 0;
}

/* Copies an attribute's value (s is after its opening quote), with &amp; as &. */
static int attr_value(const char *s, char *out, size_t n)
{
    size_t o = 0;
    for (; *s && *s != '"' && o + 1 < n; s++) {
        out[o++] = *s;
        if (!strncmp(s, "&amp;", 5)) s += 4;
    }
    out[o] = 0;
    return *s == '"' && o > 0;
}

static int b64_decode(const char *in, char *out, size_t n)
{
    static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    unsigned acc = 0, bits = 0;
    size_t o = 0;
    for (; *in && *in != '='; in++) {
        const char *c = strchr(abc, *in);
        if (!c || o + 1 >= n) return 0;
        acc = (acc << 6) | (unsigned)(c - abc);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[o++] = (char)((acc >> bits) & 0xFF);
        }
    }
    out[o] = 0;
    return o > 0;
}

/* Only a link to MediaFire itself is taken from its page */
static int mediafire_file(const char *link)
{
    char host[128];
    const char *path;
    for (const char *c = link; *c; c++)
        if ((unsigned char)*c <= ' ' || *c == 127) return 0;
    return split(link, host, sizeof(host), &path) && ends_with(host, ".mediafire.com") && path[0] == '/';
}

int resolve_mediafire_page(const char *html, char *out, size_t n)
{
    for (const char *id = html; (id = strstr(id, "id=\"downloadButton\"")) != NULL; id++) {
        /* The tag it is in, as the attributes come in any order */
        const char *tag = id, *end = strchr(id, '>');
        while (tag > html && *tag != '<') tag--;
        if (!end) return 0;
        for (const char *a = tag; a < end; a++) {
            char code[4096];
            if (!strncmp(a, "href=\"", 6) && attr_value(a + 6, out, n) && mediafire_file(out)) return 1;
            if (!strncmp(a, "data-scrambled-url=\"", 20) && attr_value(a + 20, code, sizeof(code)) &&
                b64_decode(code, out, n) && mediafire_file(out))
                return 1;
        }
    }
    return 0;
}

/* Reads what c sends, up to max bytes, into buf (max + 1 long), with any chunked coding undone. Returns its length. */
static size_t read_body(http_conn_t *c, char *buf, size_t max)
{
    size_t got = 0;
    int k;
    while (got < max && (k = http_read(c, buf + got, max - got)) > 0) got += (size_t)k;
    buf[got] = 0;
    return http_chunked(c) ? http_dechunk(buf, got) : got;
}

static int mediafire(const char *url, int insecure, const http_opts_t *opts, char *out, size_t n)
{
    http_info_t info;
    char *html = big_alloc(PAGE_MAX_BYTES + 1);
    http_conn_t *c = html ? http_get(url, -1, -1, insecure, opts, url, &info, NULL, 0) : NULL;
    size_t got = 0;
    int ok = 0;
    if (!c) {
        log_line("resolve: MediaFire's page did not come: %s", html ? info.error : "out of memory");
    } else if (info.page) {
        got = read_body(c, html, PAGE_MAX_BYTES);
        ok = resolve_mediafire_page(html, out, n);
        if (!ok) log_line("resolve: no download button in MediaFire's page (%zu bytes)", got);
    }
    if (c) http_close(c);
    big_free(html);
    return ok;
}

static const char *FILE_EXT[] = {".pkg", ".zip", ".rar", ".7z", ".iso", ".tar", ".gz", ".xz", ".bin", ".exe", ".part1", ".001", NULL};

/* 1 when the name in link (before any ? or #) ends like a file worth downloading; the extension may be followed by
 * %2B and the like, so only the end of the path is compared */
static int file_like(const char *link)
{
    size_t len = strcspn(link, "?#");
    for (int i = 0; FILE_EXT[i]; i++) {
        size_t e = strlen(FILE_EXT[i]);
        if (len >= e && !strncasecmp(link + len - e, FILE_EXT[i], e)) return 1;
    }
    /* name.part2.rar and the like */
    return 0;
}

int resolve_scan_page(const char *html, char *out, size_t n)
{
    for (const char *p = html; (p = strstr(p, "http")) != NULL; p++) {
        char link[1024];
        size_t k = 0;
        for (const char *c = p; *c && k + 1 < sizeof(link); c++) {
            if (c[0] == '\\' && c[1] == '/') continue; /* JSON writes a slash as \/ */
            if ((unsigned char)*c <= ' ' || *c == '"' || *c == '\'' || *c == '<' || *c == '>' || *c == '`') break;
            if (*c == '\\' && c[1] == 'u') break;
            link[k++] = *c;
        }
        link[k] = 0;
        if (strncasecmp(link, "https://", 8) && strncasecmp(link, "http://", 7)) continue;
        if (k > 12 && file_like(link) && k < n) {
            snprintf(out, n, "%s", link);
            return 1;
        }
    }
    return 0;
}

/* Google Drive's "can't scan this file for viruses" page: a form to drive.usercontent.google.com/download with
 * hidden inputs (id, export, confirm, uuid, at). Rebuilds the link the button sends. */
int resolve_drive_form(const char *html, char *out, size_t n)
{
    const char *f = strstr(html, "id=\"download-form\"");
    if (!f) f = strstr(html, "action=\"https://drive.usercontent.google.com/download\"");
    if (!f) return 0;
    const char *form = f;
    while (form > html && strncmp(form, "<form", 5)) form--;
    const char *end = strstr(f, "</form>");
    const char *act = strstr(form, "action=\"");
    if (!act || (end && act > end)) return 0;
    act += 8;
    size_t al = strcspn(act, "\"");
    if (al < 8 || al >= n || strncmp(act, "https://", 8)) return 0;
    size_t o = (size_t)snprintf(out, n, "%.*s", (int)al, act);
    char sep = memchr(act, '?', al) ? '&' : '?';
    int fields = 0;
    for (const char *p = form; (p = strstr(p, "<input")) != NULL && (!end || p < end); p++) {
        const char *gt = strchr(p, '>'), *nm = strstr(p, "name=\""), *vl = strstr(p, "value=\"");
        if (!gt || !nm || nm > gt) continue;
        nm += 6;
        size_t nl = strcspn(nm, "\""), vlen = 0;
        if (vl && vl < gt) {
            vl += 7;
            vlen = strcspn(vl, "\"");
        } else {
            vl = "";
        }
        if (!nl) continue;
        char val[512];
        size_t k = 0;
        for (size_t i = 0; i < vlen && k + 4 < sizeof(val); i++) {
            unsigned char ch = (unsigned char)vl[i];
            if (isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') val[k++] = (char)ch;
            else k += (size_t)snprintf(val + k, sizeof(val) - k, "%%%02X", ch);
        }
        val[k] = 0;
        int w = snprintf(out + o, n - o, "%c%.*s=%s", sep, (int)nl, nm, val);
        if (w < 0 || (size_t)w >= n - o) return 0;
        o += (size_t)w;
        sep = '&';
        fields++;
    }
    return fields > 0 && strstr(out, "id=") != NULL;
}


static void form_put(char *out, size_t n, size_t *o, const char *name, const char *s);

/* %XX and + undone, for comparing a link with a file name */
static void url_decode_into(const char *in, char *out, size_t n)
{
    size_t k = 0;
    for (; *in && k + 1 < n; in++) {
        if (*in == '%' && isxdigit((unsigned char)in[1]) && isxdigit((unsigned char)in[2])) {
            char hx[3] = { in[1], in[2], 0 };
            out[k++] = (char)strtol(hx, NULL, 16);
            in += 2;
        } else {
            out[k++] = *in == '+' ? ' ' : *in;
        }
    }
    out[k] = 0;
}

/* ---------- XFileSharing: the script many file hosts run (download1 -> countdown -> download2 -> the file) ---------- */

#define XFS_WAIT_MAX   90
#define XFS_ROUNDS     5
#define XFS_RETRY_MAX  (5 * 60)  /* a "wait N minutes" up to this is waited out, once */

/* the value of attribute name in the tag that starts at tag (up to its '>'), quoted with " or ' or not at all */
static int tag_attr(const char *tag, const char *name, char *out, size_t n)
{
    const char *end = strchr(tag, '>');
    size_t nl = strlen(name);
    out[0] = 0;
    if (!end) return 0;
    for (const char *p = tag; p + nl < end; p++) {
        if (strncasecmp(p, name, nl) || (p > tag && !isspace((unsigned char)p[-1]))) continue;
        const char *q = p + nl;
        while (q < end && isspace((unsigned char)*q)) q++;
        if (*q != '=') continue;
        q++;
        while (q < end && isspace((unsigned char)*q)) q++;
        char quote = (*q == '"' || *q == '\'') ? *q++ : 0;
        size_t k = 0;
        while (q < end && (quote ? *q != quote : !isspace((unsigned char)*q) && *q != '/') && k + 1 < n) out[k++] = *q++;
        out[k] = 0;
        return 1;
    }
    return 0;
}

static const char *find_ci_n(const char *s, const char *end, const char *word)
{
    size_t n = strlen(word);
    for (; s + n <= end; s++)
        if (!strncasecmp(s, word, n)) return s;
    return NULL;
}

int resolve_xfs_wait(const char *html)
{
    static const char *const marks[] = { "id=\"countdown\"", "id='countdown'", "class=\"seconds\"", "class='seconds'", "var countdown", "data-countdown=", "countdown_str", NULL };
    for (int i = 0; marks[i]; i++) {
        const char *p = strstr(html, marks[i]);
        if (!p) continue;
        p += strlen(marks[i]);
        for (int k = 0; k < 200 && p[k]; k++)
            if (isdigit((unsigned char)p[k])) {
                int v = atoi(p + k);
                return v < 0 ? 0 : v > XFS_WAIT_MAX ? XFS_WAIT_MAX : v;
            }
    }
    return 0;
}

int resolve_xfs_form(const char *html, const char *pass, char *action, size_t an, char *body, size_t bn, resolve_xfs_t *xi)
{
    const char *page = xi->page;
    memset(xi, 0, sizeof(*xi));
    xi->page = page;
    action[0] = 0;
    body[0] = 0;
    /* the form whose op is download1 or download2 */
    const char *op = NULL;
    int which = 0;
    for (const char *p = html; (p = strstr(p, "<input")) != NULL; p++) {
        char name[16], val[16];
        if (tag_attr(p, "name", name, sizeof(name)) && !strcmp(name, "op") && tag_attr(p, "value", val, sizeof(val)) &&
            (!strcmp(val, "download1") || !strcmp(val, "download2"))) {
            op = p;
            which = val[8] - '0';
            break;
        }
    }
    if (!op) {
        /* some sites drop op from the second form, which is then named F1 */
        const char *f1 = strstr(html, "name=\"F1\"");
        if (!f1) return 0;
        while (f1 > html && strncasecmp(f1, "<form", 5)) f1--;
        if (strncasecmp(f1, "<form", 5)) return 0;
        op = f1;
        which = 2;
    }
    const char *form = op;
    while (form > html && strncasecmp(form, "<form", 5)) form--;
    if (strncasecmp(form, "<form", 5)) return 0;
    const char *end = strstr(op, "</form>");
    if (!end) end = op + strlen(op);
    tag_attr(form, "action", action, an);
    size_t o = 0;
    for (const char *p = form; (p = find_ci_n(p, end, "<input")) != NULL; p++) {
        char name[64], type[24], val[512];
        if (!tag_attr(p, "name", name, sizeof(name)) || !name[0]) continue;
        tag_attr(p, "type", type, sizeof(type));
        if (!tag_attr(p, "value", val, sizeof(val))) val[0] = 0;
        if (!strcasecmp(type, "submit") || !strcasecmp(type, "image")) {
            /* the free button only */
            if (!strstr(name, "free") && strcasecmp(name, "method_free")) continue;
            if (!val[0]) snprintf(val, sizeof(val), "Free Download");
        } else if (!strcasecmp(type, "checkbox") || !strcasecmp(type, "radio")) {
            const char *gt = strchr(p, '>');
            if (!gt || !find_ci_n(p, gt, "checked")) continue;
        } else if (!strcasecmp(type, "password") || !strcmp(name, "password")) {
            xi->password = 1;
            if (!pass || !pass[0]) continue;
            snprintf(val, sizeof(val), "%s", pass);
        } else if (!strcmp(name, "code") || strstr(name, "captcha")) {
            xi->captcha = 1;
            continue;
        }
        if (!strcmp(name, "fname")) snprintf(xi->fname, sizeof(xi->fname), "%s", val);
        if (!strcmp(name, "referer") && !val[0] && xi->page) snprintf(val, sizeof(val), "%s", xi->page);
        form_put(body, bn, &o, name, val);
    }
    /* a button outside the inputs: <button name="method_free" ...> */
    if (!strstr(body, "method_free=")) {
        const char *b = find_ci_n(form, end, "name=\"method_free\"");
        if (b) form_put(body, bn, &o, "method_free", "Free Download");
    }
    static const char *const caps[] = { "g-recaptcha", "h-captcha", "cf-turnstile", "frc-captcha", "solvemedia", NULL };
    for (int i = 0; caps[i]; i++)
        if (find_ci_n(form, end, caps[i])) xi->captcha = 1;
    xi->wait = resolve_xfs_wait(html);
    return which;
}

int resolve_xfs_link(const char *html, const char *fname, char *out, size_t n)
{
    /* the page after download2: a link with the file's name in it, or the one marked as the direct link */
    const char *p = strstr(html, "id=\"direct_link\"");
    if (!p) p = strstr(html, "class=\"direct_link\"");
    if (p) {
        const char *h = strstr(p, "href=");
        if (h && h - p < 600) {
            while (h > html && *h != '<') h--;
            if (tag_attr(h, "href", out, n) && !strncasecmp(out, "http", 4)) return 1;
        }
    }
    /* a video player's file: "..." and the "Download Link" box */
    const char *f = strstr(html, "file: \"");
    if (!f) f = strstr(html, "file:\"");
    if (f) {
        f = strchr(f, '"') + 1;
        size_t k = strcspn(f, "\"");
        if (k > 10 && k < n && !strncasecmp(f, "http", 4)) {
            memcpy(out, f, k);
            out[k] = 0;
            return 1;
        }
    }
    const char *ta = strstr(html, "Download Link</h2>");
    if (ta && (ta = strstr(ta, "<textarea")) && (ta = strchr(ta, '>'))) {
        ta++;
        while (isspace((unsigned char)*ta)) ta++;
        size_t k = strcspn(ta, "<\r\n ");
        if (k > 10 && k < n && !strncasecmp(ta, "http", 4)) {
            memcpy(out, ta, k);
            out[k] = 0;
            return 1;
        }
    }
    if (fname && fname[0]) {
        for (const char *a = html; (a = strstr(a, "href=")) != NULL; a++) {
            const char *t = a;
            while (t > html && *t != '<') t--;
            if (tag_attr(t, "href", out, n) && !strncasecmp(out, "http", 4)) {
                char dec[512];
                url_decode_into(out, dec, sizeof(dec));
                if (strstr(dec, fname) || strstr(out, fname)) return 1;
            }
        }
    }
    /* the host's file servers: /d/<token>/ or /files/<n>/<token>/ */
    for (const char *a = html; (a = strstr(a, "http")) != NULL; a++) {
        size_t k = strcspn(a, "\"'<> ");
        if (k < 12 || k >= n || (strncmp(a, "https://", 8) && strncmp(a, "http://", 7))) continue;
        const char *h = strstr(a, "://") + 3, *path = h + strcspn(h, "/\"'<> ");
        if (path >= a + k) continue;
        size_t rest = (size_t)(a + k - path);
        int dpath = rest > 4 && !strncmp(path, "/d/", 3);
        int fpath = rest > 10 && !strncmp(path, "/files/", 7) && isdigit((unsigned char)path[7]);
        if (dpath || fpath) {
            memcpy(out, a, k);
            out[k] = 0;
            return 1;
        }
    }
    out[0] = 0;
    return resolve_scan_page(html, out, n);
}

/* 1 when word is in text, case aside */
static int strcasestr_any(const char *text, const char *word)
{
    size_t n = strlen(word);
    for (; *text; text++)
        if (!strncasecmp(text, word, n)) return 1;
    return 0;
}

/* Seconds in a text like "You have to wait 1 hour, 5 minutes, 20 seconds"; -1 when it has none */
int resolve_xfs_seconds(const char *text)
{
    long total = 0;
    int any = 0;
    for (const char *p = text; *p; p++) {
        if (!isdigit((unsigned char)*p) || (p > text && isdigit((unsigned char)p[-1]))) continue;
        long v = strtol(p, NULL, 10);
        const char *u = p;
        while (isdigit((unsigned char)*u)) u++;
        while (*u == ' ') u++;
        if (!strncasecmp(u, "hour", 4)) total += v * 3600, any = 1;
        else if (!strncasecmp(u, "min", 3)) total += v * 60, any = 1;
        else if (!strncasecmp(u, "sec", 3)) total += v, any = 1;
    }
    return any ? (int)(total > 86400 ? 86400 : total) : -1;
}

int resolve_xfs_problem(const char *msg, int *wait_s)
{
    static const struct { const char *w; int kind; } k[] = {
        { "not found", XFS_GONE }, { "was removed", XFS_GONE }, { "has been removed", XFS_GONE }, { "no longer available", XFS_GONE },
        { "deleted", XFS_GONE }, { "maintenance", XFS_LATER }, { "maintainance", XFS_LATER }, { "premium", XFS_PREMIUM },
        { "too large", XFS_PREMIUM }, { "up to", XFS_PREMIUM }, { "country", XFS_PLACE }, { "your ip", XFS_PLACE },
        { "region", XFS_PLACE }, { "expired", XFS_AGAIN }, { "skipped countdown", XFS_AGAIN }, { "wait", XFS_WAIT },
        { "limit", XFS_WAIT }, { "slot", XFS_WAIT },
    };
    *wait_s = -1;
    char low[300];
    size_t i = 0;
    for (; msg[i] && i + 1 < sizeof(low); i++) low[i] = (char)tolower((unsigned char)msg[i]);
    low[i] = 0;
    for (size_t j = 0; j < sizeof(k) / sizeof(k[0]); j++)
        if (strstr(low, k[j].w)) {
            if (k[j].kind == XFS_WAIT) *wait_s = resolve_xfs_seconds(msg);
            return k[j].kind;
        }
    return msg[0] ? XFS_OTHER : XFS_NONE;
}

/* What the host says when it does not give the file (class="err"), cut short, for the log */
static void xfs_err(const char *html, char *out, size_t n)
{
    const char *p = strstr(html, "class=\"err\"");
    if (!p) p = strstr(html, "class='err'");
    if (!p) p = strstr(html, "<center><b>");
    if (!p) p = strstr(html, "<Center><b>");
    out[0] = 0;
    if (!p || !(p = strchr(p, '>'))) return;
    p++;
    size_t k = 0;
    int in_tag = 0;
    for (; *p && k + 1 < n && strncmp(p, "</div", 5) && strncmp(p, "</font", 6) && strncasecmp(p, "</center", 8) && strncmp(p, "</td", 4); p++) {
        if (*p == '<') in_tag = 1;
        else if (*p == '>') in_tag = 0;
        else if (!in_tag && (k || !isspace((unsigned char)*p))) out[k++] = isspace((unsigned char)*p) ? ' ' : *p;
    }
    out[k] = 0;
}

/* Runs the forms from html (the page at url). Returns 1 with the file's link in out; *pass_need set when it asks
 * for a password (1 none given, 2 wrong). */
static int xfs(const char *url, int insecure, const char *pass, char *html, char *out, size_t n, int *pass_need)
{
    char *action = malloc(HTTP_URL_MAX * 5 + 2048);
    if (!action) return 0;
    char *page = action + HTTP_URL_MAX, *loc = page + HTTP_URL_MAX, *target = loc + HTTP_URL_MAX, *next = target + HTTP_URL_MAX;
    char *body = next + HTTP_URL_MAX;
    const size_t body_n = 2048;
    char got[256] = "", cookie[300] = "lang=english", err[160] = "", why[300] = "", msg[300];
    int ok = 0, status = 0, waited = 0;
    resolve_xfs_t xi;
    snprintf(page, HTTP_URL_MAX, "%s", url);
    for (int round = 0; round < XFS_ROUNDS && !ok; round++) {
        memset(&xi, 0, sizeof(xi));
        xi.page = page;
        int op = resolve_xfs_form(html, pass, action, HTTP_URL_MAX, body, body_n, &xi);
        xfs_err(html, msg, sizeof(msg));
        int wait_s, kind = resolve_xfs_problem(msg, &wait_s);
        if (kind == XFS_WAIT && wait_s > 0 && wait_s <= XFS_RETRY_MAX && !waited) {
            /* the free download limit, short: wait it out and start again from the file's page */
            log_line("resolve: XFileSharing: the site says \"%.120s\": waiting %d s and starting again", msg, wait_s);
            sleep_ms(wait_s * 1000 + 2000);
            waited = 1;
            if (!http_call_ex(NULL, cookie, "GET", url, insecure, NULL, NULL, NULL, 0, html, PAGE_MAX_BYTES, &status, NULL, 0, NULL, 0, err,
                              sizeof(err))) {
                snprintf(why, sizeof(why), "%s", err);
                break;
            }
            snprintf(page, HTTP_URL_MAX, "%s", url);
            continue;
        }
        if (kind != XFS_NONE && kind != XFS_AGAIN && (!op || kind != XFS_OTHER)) {
            snprintf(why, sizeof(why), "%s: %.200s",
                     kind == XFS_GONE ? "the file was deleted" : kind == XFS_LATER ? "the site is in maintenance, try later" :
                     kind == XFS_PREMIUM ? "the site gives this file to premium accounts only" :
                     kind == XFS_PLACE ? "the site refuses this country or IP" :
                     kind == XFS_WAIT ? (wait_s > 0 ? "the site's free download limit" : "the site asks to wait") : "the site said",
                     msg);
            break;
        }
        if (!op) {
            if (round && resolve_xfs_link(html, got, out, n)) ok = 1;
            else if (round) snprintf(why, sizeof(why), "no file link after the download button");
            break;
        }
        if (xi.fname[0]) snprintf(got, sizeof(got), "%s", xi.fname);
        if (xi.captcha) {
            snprintf(why, sizeof(why), "the page asks for a captcha: use \"Open the page here\"");
            break;
        }
        if (xi.password && (!pass || !pass[0])) {
            snprintf(why, sizeof(why), "the file has a password");
            if (pass_need) *pass_need = 1;
            break;
        }
        if (round && xi.password && pass && pass[0] && strcasestr_any(html, "wrong password")) {
            snprintf(why, sizeof(why), "the password is wrong");
            if (pass_need) *pass_need = 2;
            break;
        }
        if (!action[0] || !http_url_resolve(page, action, target, HTTP_URL_MAX)) memmove(target, page, strlen(page) + 1);
        if (xi.wait) {
            log_line("resolve: XFileSharing (form %d): waiting %d s, as the page counts down", op, xi.wait);
            sleep_ms(xi.wait * 1000 + 1000);
        } else {
            log_line("resolve: XFileSharing (form %d): sending the free download form", op);
        }
        char set[200] = "";
        if (!http_call_ex(page, cookie, "POST", target, insecure, NULL, "application/x-www-form-urlencoded", body, strlen(body), html,
                          PAGE_MAX_BYTES, &status, loc, HTTP_URL_MAX, set, sizeof(set), err, sizeof(err))) {
            snprintf(why, sizeof(why), "%s", err);
            break;
        }
        /* the site's session cookie goes along from now on, with the language */
        if (set[0] && !strstr(cookie, set) && strlen(cookie) + strlen(set) + 3 < sizeof(cookie)) {
            strcat(cookie, "; ");
            strcat(cookie, set);
        }
        memmove(page, target, strlen(target) + 1);
        if (status >= 300 && status < 400 && loc[0]) {
            /* a redirect to another form (op=...) is not the file */
            if (strstr(loc, "op=")) {
                if (!http_url_resolve(target, loc, next, HTTP_URL_MAX) ||
                    !http_call_ex(target, cookie, "GET", next, insecure, NULL, NULL, NULL, 0, html, PAGE_MAX_BYTES, &status, NULL, 0, NULL, 0, err,
                                  sizeof(err))) {
                    snprintf(why, sizeof(why), "%s", err[0] ? err : "a bad redirect");
                    break;
                }
                memmove(page, next, strlen(next) + 1);
                continue;
            }
            ok = http_url_resolve(target, loc, out, n);
            break;
        }
        if (status != 200) {
            snprintf(why, sizeof(why), "HTTP %d", status);
            break;
        }
    }
    if (!ok && !why[0]) snprintf(why, sizeof(why), "too many forms, no file");
    if (ok) {
        char host[128];
        const char *path;
        if (split(out, host, sizeof(host), &path)) log_line("resolve: XFileSharing: the file is at %s", host);
    } else {
        log_line("resolve: XFileSharing: %s", why);
        set_why(why);
    }
    free(action);
    return ok;
}

int resolve_from_page(const char *url, int insecure, const http_opts_t *opts, char *out, size_t n, int *pass_need)
{
    http_info_t info;
    char *html = big_alloc(PAGE_MAX_BYTES + 1);
    http_conn_t *c = html ? http_get(url, -1, -1, insecure, opts, url, &info, NULL, 0) : NULL;
    size_t got = 0;
    int ok = 0;
    if (c) {
        got = read_body(c, html, PAGE_MAX_BYTES);
        resolve_xfs_t xi = { 0 };
        char act[8], probe_body[16];
        int xfs_op = resolve_xfs_form(html, NULL, act, sizeof(act), probe_body, sizeof(probe_body), &xi);
        if (xfs_op) {
            http_close(c);
            c = NULL;
            log_line("resolve: the page runs XFileSharing: going through its download forms");
            ok = xfs(url, insecure, opts ? opts->pass : NULL, html, out, n, pass_need);
        } else if (resolve_drive_form(html, out, n)) {
            ok = 1;
            log_line("resolve: Google Drive's virus-scan warning: going on as its button does");
        } else if (strstr(url, "drive.usercontent.google.com") && (strstr(html, "Quota exceeded") || strstr(html, "Too many users") || strstr(html, "excedida"))) {
            log_line("resolve: Google Drive: the file's download quota is used up for today (too many downloads); try later or copy it to your own Drive");
        } else if (strstr(url, "drive.usercontent.google.com") && (strstr(html, "accounts.google.com/ServiceLogin") || strstr(html, "Sign in"))) {
            log_line("resolve: Google Drive: the file is not public (it asks to sign in)");
        } else {
            ok = resolve_scan_page(html, out, n);
            log_line(ok ? "resolve: the page holds a file link" : "resolve: no file link in the page (%zu bytes)", got);
        }
        if (c) http_close(c);
    }
    big_free(html);
    return ok;
}

/* ---------- Rootz: /d/<id> -> the page's token -> its API -> proxy-download, which sends the file ---------- */

#define ROOTZ_WAIT_MAX 90

int resolve_rootz_token(const char *html, char *out, size_t n)
{
    const char *p = strstr(html, "pageToken");
    if (!p) return 0;
    p += 9;
    /* "pageToken":"..." in the page's JSON, its quotes often escaped (\") */
    while (*p == '\\' || *p == '"' || *p == ':' || *p == ' ') p++;
    size_t k = 0;
    while ((isalnum((unsigned char)p[k]) || p[k] == '.' || p[k] == '-' || p[k] == '_') && k + 1 < n) {
        out[k] = p[k];
        k++;
    }
    out[k] = 0;
    return k >= 8 && !(isalnum((unsigned char)p[k]) || p[k] == '.' || p[k] == '-' || p[k] == '_');
}

int resolve_rootz_answer(const char *json, const char *host, char *out, size_t n, int *wait_s, char *why, size_t whyn)
{
    char file_id[128];
    const char *data = json_get(json, "data");
    *wait_s = 0;
    if (!json_bool(json, "success", 0) || !data || *data != '{') {
        if (!json_str(json, "error", why, whyn)) snprintf(why, whyn, "the site said no");
        return 0;
    }
    if (json_bool(data, "passwordProtected", 0)) {
        snprintf(why, whyn, "the file has a password");
        return 0;
    }
    if (!json_bool(data, "downloadAllowed", 1)) {
        snprintf(why, whyn, "the site does not allow the download now");
        return 0;
    }
    if (!json_str(data, "fileId", file_id, sizeof(file_id)) || !file_id[0] || strcspn(file_id, "/?#&% ") != strlen(file_id)) {
        snprintf(why, whyn, "no file id in the answer");
        return 0;
    }
    long long w = json_num(data, "waitSeconds", 0), cd = json_num(data, "cooldownRemaining", 0);
    *wait_s = (int)(w > cd ? w : cd);
    if (*wait_s < 0) *wait_s = 0;
    int k = snprintf(out, n, "https://%s/api/files/proxy-download/%s", host, file_id);
    return k > 0 && (size_t)k < n;
}

static int rootz(const char *url, const char *host, const char *path, int insecure, const http_opts_t *opts, char *out, size_t n)
{
    char id[64], api[256], why[160] = "";
    if (strncmp(path, "/d/", 3) || !take_id(path + 3, id, sizeof(id))) return 0;
    http_info_t info;
    char *buf = big_alloc(PAGE_MAX_BYTES + 1);
    http_opts_t *o = calloc(1, sizeof(*o));
    int ok = 0, wait_s = 0;
    if (!buf || !o) goto done;
    if (opts) *o = *opts;
    http_conn_t *c = http_get(url, -1, -1, insecure, o, url, &info, NULL, 0);
    if (!c) {
        log_line("resolve: Rootz's page did not come: %s", info.error);
        goto done;
    }
    read_body(c, buf, PAGE_MAX_BYTES);
    http_close(c);
    if (!resolve_rootz_token(buf, o->xval, sizeof(o->xval))) {
        log_line("resolve: no page token in Rootz's page");
        goto done;
    }
    snprintf(o->xname, sizeof(o->xname), "X-Page-Token");
    snprintf(o->referer, sizeof(o->referer), "%s", url);
    snprintf(api, sizeof(api), "https://%s/api/files/download-by-short?shortId=%s", host, id);
    c = http_get(api, -1, -1, insecure, o, api, &info, NULL, 0);
    if (!c) {
        log_line("resolve: Rootz's API did not answer: %s", info.error);
        goto done;
    }
    read_body(c, buf, PAGE_MAX_BYTES);
    http_close(c);
    if (!(ok = resolve_rootz_answer(buf, host, out, n, &wait_s, why, sizeof(why)))) {
        log_line("resolve: Rootz: %s", why);
        set_why(why);
        goto done;
    }
    if (wait_s > 0) {
        int w = wait_s > ROOTZ_WAIT_MAX ? ROOTZ_WAIT_MAX : wait_s;
        log_line("resolve: Rootz asks to wait %d s; waiting %d s", wait_s, w);
        sleep_ms(w * 1000 + 500);
    }
done:
    if (o) memset(o, 0, sizeof(*o));
    free(o);
    big_free(buf);
    return ok;
}

/* ---------- AkiraBox: /<id>/file -> wait what /api/limits says -> POST /api/files/<id>/download gives the link ---------- */

#define AKIRA_ANSWER 16384
#define AKIRA_WAIT_MAX 60

int resolve_akirabox_id(const char *path, char *out, size_t n)
{
    /* /<id>/file, the id 4 to 40 letters and digits (the site's own pattern) */
    size_t k = 0;
    if (*path++ != '/') return 0;
    while (isalnum((unsigned char)path[k]) && k < 40 && k + 1 < n) {
        out[k] = path[k];
        k++;
    }
    out[k] = 0;
    if (k < 4 || strncmp(path + k, "/file", 5)) return 0;
    const char *end = path + k + 5;
    return *end == 0 || *end == '/' || *end == '?' || *end == '#';
}

int resolve_akirabox_answer(const char *json, char *out, size_t n, char *why, size_t whyn)
{
    if (json_str(json, "url", out, n) && !strncasecmp(out, "https://", 8) && strcspn(out, " \r\n\"") == strlen(out)) return 1;
    out[0] = 0;
    if (json_bool(json, "captcha", 0)) snprintf(why, whyn, "the site asks for a captcha");
    else if (!json_str(json, "error", why, whyn) || !why[0]) snprintf(why, whyn, "no link in the answer");
    return 0;
}

static int akirabox(const char *path, int insecure, char *out, size_t n)
{
    char id[48], page[128], api[160], why[200] = "", err[160] = "";
    int status = 0, ok = 0;
    if (!strncmp(path, "/downloads", 10)) {
        log_line("resolve: AkiraBox's /downloads page keeps the file in the browser; paste the link akirabox.to/<id>/file");
        return 0;
    }
    if (!resolve_akirabox_id(path, id, sizeof(id))) return 0;
    char *ans = malloc(AKIRA_ANSWER);
    if (!ans) return 0;
    snprintf(page, sizeof(page), "https://akirabox.to/%s/file", id);
    /* The page waits what the site's limits say (3 s when they do not come) before asking for the link */
    int wait = 3;
    if (http_call_from(page, "GET", "https://akirabox.to/api/limits", insecure, NULL, NULL, NULL, 0, ans, AKIRA_ANSWER, &status, err, sizeof(err)) &&
        status == 200) {
        const char *cur = json_get(ans, "current");
        if (cur && *cur == '{') {
            wait = (int)json_num(cur, "downloadWaitingTime", 3);
            if (json_bool(cur, "downloadCaptcha", 0)) log_line("resolve: AkiraBox says it may ask for a captcha");
        }
    }
    if (wait < 0) wait = 0;
    if (wait > AKIRA_WAIT_MAX) wait = AKIRA_WAIT_MAX;
    if (wait) {
        log_line("resolve: AkiraBox: waiting %d s, as its page does", wait);
        sleep_ms(wait * 1000 + 500);
    }
    snprintf(api, sizeof(api), "https://akirabox.to/api/files/%s/download", id);
    for (int tries = 0; tries < 2 && !ok; tries++) {
        status = 0;
        if (!http_call_from(page, "POST", api, insecure, NULL, "application/json", "{}", 2, ans, AKIRA_ANSWER, &status, err, sizeof(err))) {
            snprintf(why, sizeof(why), "%s", err);
        } else if (!(ok = resolve_akirabox_answer(ans, out, n, why, sizeof(why))) && status >= 500 && !tries) {
            sleep_ms(700); /* the page tries again after 700 ms on a 5xx */
            continue;
        }
        break;
    }
    if (!ok) {
        log_line("resolve: AkiraBox: %s (HTTP %d)", why, status);
        set_why(why);
    }
    free(ans);
    return ok;
}

/* ---------- 1fichier: /?<id> -> wait its counter (60 s) -> POST the form -> https://a-N.1fichier.com/c... ---------- */

#define FICHIER_PAGE   (256 * 1024)
#define FICHIER_CT_MAX 120
#define FICHIER_RETRY_MIN 5

int resolve_1fichier_counter(const char *html)
{
    const char *p = strstr(html, "var ct");
    if (!p) return 60;
    p += 6;
    while (*p == ' ' || *p == '=') p++;
    int ct = atoi(p);
    return ct < 0 ? 0 : ct > FICHIER_CT_MAX ? FICHIER_CT_MAX : ct;
}

/* The minutes in "You must wait N minutes", 0 when the page does not say it */
static int fichier_wait_minutes(const char *html)
{
    const char *p = strstr(html, "You must wait ");
    return p ? atoi(p + 14) : 0;
}

int resolve_1fichier_answer(const char *html, char *out, size_t n, int *wait_min, char *why, size_t whyn)
{
    *wait_min = 0;
    out[0] = 0;
    for (const char *p = html; (p = strstr(p, "https://a-")) != NULL; p++) {
        const char *q = p + 10;
        while (isdigit((unsigned char)*q)) q++;
        if (q == p + 10 || strncmp(q, ".1fichier.com/", 14)) continue;
        size_t len = strcspn(p, "\"' <>\r\n");
        if (len >= n) continue;
        memcpy(out, p, len);
        out[len] = 0;
        return 1;
    }
    if (strstr(html, "name=\"pass\"")) snprintf(why, whyn, "the file has a password");
    else if ((*wait_min = fichier_wait_minutes(html)) > 0) snprintf(why, whyn, "1fichier asks to wait %d minute(s) between free downloads", *wait_min);
    else if (strstr(html, "not found") || strstr(html, "deleted")) snprintf(why, whyn, "the file is not there (deleted?)");
    else snprintf(why, whyn, "no download link in the answer");
    return 0;
}

int resolve_1fichier_url(const char *path, char *out, size_t n)
{
    /* /?<id> and nothing else: with more after the id (&af=... an affiliate code) the site shows its home page */
    char id[64];
    if (path[0] != '/' || path[1] != '?') return 0;
    size_t k = 0;
    while (isalnum((unsigned char)path[2 + k]) && k + 1 < sizeof(id)) {
        id[k] = path[2 + k];
        k++;
    }
    id[k] = 0;
    if (k < 8) return 0;
    int w = snprintf(out, n, "https://1fichier.com/?%s", id);
    return w > 0 && (size_t)w < n;
}

int resolve_1fichier_name(const char *html, char *out, size_t n)
{
    static const char mark[] = "class=\"tier-name\">";
    const char *p = strstr(html, mark);
    if (!p || n == 0) return 0;
    p += sizeof(mark) - 1;
    size_t k = 0;
    while (*p && *p != '<' && k + 1 < n) {
        static const struct { const char *e; char c; } ent[] = { { "&amp;", '&' }, { "&quot;", '"' }, { "&#39;", '\'' }, { "&lt;", '<' }, { "&gt;", '>' } };
        int took = 0;
        for (size_t i = 0; i < sizeof(ent) / sizeof(ent[0]) && !took; i++) {
            size_t el = strlen(ent[i].e);
            if (!strncmp(p, ent[i].e, el)) {
                out[k++] = ent[i].c;
                p += el;
                took = 1;
            }
        }
        if (!took) out[k++] = *p++;
    }
    while (k > 0 && isspace((unsigned char)out[k - 1])) k--;
    out[k] = 0;
    return k > 0 && *p == '<';
}

static int fichier(const char *path, int insecure, const char *pass, char *out, size_t n, resolve_info_t *ri)
{
    char why[200] = "", err[160] = "", url[128], body[400] = "";
    size_t bl = 0;
    int asks_pass = 0;
    int status = 0, ok = 0, wait_min = 0;
    if (!resolve_1fichier_url(path, url, sizeof(url))) return 0;
    char *html = big_alloc(FICHIER_PAGE);
    if (!html) return 0;
    if (!http_call_from(NULL, "GET", url, insecure, NULL, NULL, NULL, 0, html, FICHIER_PAGE, &status, err, sizeof(err)) || status != 200) {
        log_line("resolve: 1fichier's page did not come: %s", err[0] ? err : "not found");
        big_free(html);
        return 0;
    }
    if (strstr(html, "name=\"pass\"")) {
        asks_pass = 1;
        if (!pass || !pass[0]) {
            log_line("resolve: 1fichier: the file has a password: type it on the download's card");
            if (ri) ri->pass = 1;
            big_free(html);
            return 0;
        }
        form_put(body, sizeof(body), &bl, "pass", pass);
    }
    if (!asks_pass && !strstr(html, "id=\"f1\"")) {
        int m = fichier_wait_minutes(html);
        if (m > 0) log_line("resolve: 1fichier asks to wait %d minute(s) between free downloads", m);
        else log_line("resolve: 1fichier: no download form in the page (deleted file?)");
        big_free(html);
        return 0;
    }
    int ct = resolve_1fichier_counter(html);
    if (ri) {
        /* The free link works for one request: the download is that request, so the name comes from here */
        ri->one_shot = 1;
        if (!resolve_1fichier_name(html, ri->name, sizeof(ri->name))) ri->name[0] = 0;
    }
    for (int tries = 0; tries < 2 && !ok; tries++) {
        log_line("resolve: 1fichier: waiting %d s, as its page counts down", ct);
        sleep_ms(ct * 1000 + 1000);
        status = 0;
        /* The free download form: its boxes left unticked, which gives an https link with the file's name */
        if (!http_call_from(url, "POST", url, insecure, NULL, "application/x-www-form-urlencoded", body, bl, html, FICHIER_PAGE, &status, err, sizeof(err))) {
            snprintf(why, sizeof(why), "%s", err);
            break;
        }
        if (asks_pass && strstr(html, "name=\"pass\"")) {
            snprintf(why, sizeof(why), "the password is wrong");
            if (ri) {
                ri->pass = 2;
                ri->one_shot = 0;
            }
            break;
        }
        if ((ok = resolve_1fichier_answer(html, out, n, &wait_min, why, sizeof(why))) != 0) break;
        if (wait_min <= 0 || wait_min > FICHIER_RETRY_MIN || tries) break;
        log_line("resolve: %s; waiting and trying again", why);
        sleep_ms(wait_min * 60000);
    }
    if (!ok) {
        log_line("resolve: 1fichier: %s (HTTP %d)", why, status);
        set_why(why);
    }
    big_free(html);
    return ok;
}

/* ---------- MEGA: the API gives a link to the ciphered file; the key is in the link after # ---------- */

#define MEGA_API "https://g.api.mega.co.nz/cs"
#define MEGA_ANSWER 16384

/* base64url (MEGA's: - and _, no padding) into out; returns the bytes, or -1 */
static long b64url_decode(const char *in, size_t len, uint8_t *out, size_t max)
{
    unsigned acc = 0, bits = 0;
    size_t o = 0;
    for (size_t i = 0; i < len; i++) {
        int c = in[i], v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '-' || c == '+') v = 62;
        else if (c == '_' || c == '/') v = 63;
        else if (c == '=') break;
        else return -1;
        acc = (acc << 6) | (unsigned)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (o >= max) return -1;
            out[o++] = (uint8_t)(acc >> bits);
        }
    }
    return (long)o;
}

int resolve_mega_link(const char *url, char *id, size_t idn, uint8_t key[32])
{
    char host[64];
    const char *path, *k;
    if (!split(url, host, sizeof(host), &path) || (strcmp(host, "mega.nz") && strcmp(host, "mega.co.nz") && strcmp(host, "mega.io"))) return 0;
    const char *p;
    if (!strncmp(path, "/file/", 6)) {
        p = path + 6;
        k = strchr(p, '#');
    } else if (!strncmp(path, "/#!", 3)) {
        p = path + 3;
        k = strchr(p, '!');
    } else {
        return 0;
    }
    size_t il = strcspn(p, "#!/?");
    if (!k || il < 6 || il >= idn) return 0;
    memcpy(id, p, il);
    id[il] = 0;
    for (size_t i = 0; i < il; i++)
        if (!isalnum((unsigned char)id[i]) && id[i] != '-' && id[i] != '_') return 0;
    k++;
    return b64url_decode(k, strcspn(k, "/?#!&"), key, 32) == 32;
}

void resolve_mega_key(const uint8_t key[32], uint8_t aes_key[16], uint8_t nonce[8])
{
    for (int i = 0; i < 16; i++) aes_key[i] = key[i] ^ key[i + 16];
    memcpy(nonce, key + 16, 8);
}

int resolve_mega_name(const char *at, const uint8_t aes_key[16], char *out, size_t n)
{
    uint8_t ct[1024], pt[1024 + 1], iv[16] = { 0 };
    long len = b64url_decode(at, strlen(at), ct, sizeof(ct));
    if (len < 16) return 0;
    len -= len % 16;
    aes_t a;
    aes_init_dec(&a, aes_key, 128);
    aes_cbc_decrypt(&a, iv, ct, pt, (size_t)len);
    pt[len] = 0;
    /* "MEGA{"n":"name",...}" padded with zero bytes */
    return !strncmp((char *)pt, "MEGA{", 5) && json_str((char *)pt + 4, "n", out, n) && out[0];
}

int resolve_mega_answer(const char *json, char *out, size_t n, long long *size, char *at, size_t atn, char *why, size_t whyn)
{
    const char *item = NULL, *p = json;
    while (*p == ' ' || *p == '\n' || *p == '\r') p++;
    if (*p == '-' || isdigit((unsigned char)*p)) {
        item = p;
    } else if (*p != '[' || !json_next(p, &item) || !item) {
        snprintf(why, whyn, "MEGA gave no answer");
        return 0;
    }
    if (*item == '-' || isdigit((unsigned char)*item)) {
        int e = atoi(item);
        snprintf(why, whyn, "%s (MEGA error %d)",
                 e == -9 ? "the file is not there (deleted or a wrong link)" :
                 e == -16 ? "the file was taken down" :
                 e == -17 || e == -18 ? "MEGA's transfer limit or a busy server: try later" :
                 e == -11 ? "access denied" : "MEGA refused", e);
        return 0;
    }
    if (*item != '{' || !json_str(item, "g", out, n) || strncasecmp(out, "http", 4)) {
        long long efq = json_num(item, "e", 0);
        if (efq) snprintf(why, whyn, "MEGA refused (error %lld)", efq);
        else snprintf(why, whyn, "no download link in MEGA's answer");
        out[0] = 0;
        return 0;
    }
    *size = json_num(item, "s", -1);
    if (!json_str(item, "at", at, atn)) at[0] = 0;
    return 1;
}

static int mega(const char *url, int insecure, char *out, size_t n, resolve_info_t *ri)
{
    char id[64], body[160], api[96], why[200] = "", err[160] = "", at[1400];
    uint8_t key[32], aes_key[16], nonce[8];
    int status = 0, ok = 0;
    long long size = -1;
    if (!resolve_mega_link(url, id, sizeof(id), key)) {
        log_line("resolve: MEGA: the link has no file key (the part after #)");
        return 0;
    }
    resolve_mega_key(key, aes_key, nonce);
    char *ans = malloc(MEGA_ANSWER);
    if (!ans) return 0;
    snprintf(api, sizeof(api), "%s?id=%u", MEGA_API, (unsigned)(now_ms() & 0x7fffffff));
    snprintf(body, sizeof(body), "[{\"a\":\"g\",\"g\":1,\"ssl\":2,\"p\":\"%s\"}]", id);
    if (!http_call_from("https://mega.nz/", "POST", api, insecure, NULL, "application/json", body, strlen(body), ans, MEGA_ANSWER, &status, err, sizeof(err)))
        snprintf(why, sizeof(why), "%s", err);
    else if ((ok = resolve_mega_answer(ans, out, n, &size, at, sizeof(at), why, sizeof(why))) != 0 && ri) {
        ri->aes_ctr = 1;
        memcpy(ri->key, aes_key, 16);
        memcpy(ri->nonce, nonce, 8);
        if (!at[0] || !resolve_mega_name(at, aes_key, ri->name, sizeof(ri->name))) ri->name[0] = 0;
        log_line("resolve: MEGA: %lld bytes, ciphered; deciphered as it comes", size);
    }
    if (!ok) {
        log_line("resolve: MEGA: %s", why);
        set_why(why);
    }
    else if (!ri) {
        /* Without somewhere to keep the key the bytes would be written ciphered */
        log_line("resolve: MEGA: the link needs the download's deciphering");
        out[0] = 0;
        ok = 0;
    }
    memset(key, 0, sizeof(key));
    memset(aes_key, 0, sizeof(aes_key));
    free(ans);
    return ok;
}

/* ---------- FileKeeper: share link -> 302 to /download with a file_code cookie -> countdown page ->
 * POST op=download2 -> 302 to the file (edgeNN.fetchio.cc) ---------- */

#define FK_WAIT_MAX 30

/* the value of data-<name>="..." inside the countdown element */
static int fk_attr(const char *el, const char *name, char *out, size_t n)
{
    char key[48];
    snprintf(key, sizeof(key), "data-%s=\"", name);
    const char *end = strchr(el, '>'), *p = strstr(el, key);
    out[0] = 0;
    if (!p || (end && p > end)) return 0;
    p += strlen(key);
    size_t k = strcspn(p, "\"");
    if (k >= n) return 0;
    memcpy(out, p, k);
    out[k] = 0;
    return 1;
}

int resolve_filekeeper_page(const char *html, resolve_fk_t *fk)
{
    char v[64];
    memset(fk, 0, sizeof(*fk));
    const char *el = strstr(html, "id=\"download-countdown\"");
    if (!el) return 0;
    while (el > html && *el != '<') el--;
    if (!fk_attr(el, "code", fk->code, sizeof(fk->code)) || !fk->code[0]) return 0;
    fk_attr(el, "rand", fk->rand, sizeof(fk->rand));
    fk_attr(el, "referer", fk->referer, sizeof(fk->referer));
    fk_attr(el, "method", fk->method, sizeof(fk->method));
    if (!fk->method[0]) snprintf(fk->method, sizeof(fk->method), "Free download");
    fk->countdown = fk_attr(el, "countdown", v, sizeof(v)) && v[0] ? atoi(v) : 5;
    if (fk->countdown < 0) fk->countdown = 0;
    if (fk->countdown > FK_WAIT_MAX) fk->countdown = FK_WAIT_MAX;
    fk->password = fk_attr(el, "has-password", v, sizeof(v)) && !strcmp(v, "true");
    fk->captcha = fk_attr(el, "has-captcha", v, sizeof(v)) && !strcmp(v, "true");
    return 1;
}

/* form encoding (application/x-www-form-urlencoded) of s, appended at out + *o */
static void form_put(char *out, size_t n, size_t *o, const char *name, const char *s)
{
    int w = snprintf(out + *o, n - *o, "%s%s=", *o ? "&" : "", name);
    if (w < 0 || (size_t)w >= n - *o) return;
    *o += (size_t)w;
    for (; *s && *o + 4 < n; s++) {
        unsigned char ch = (unsigned char)*s;
        if (isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') out[(*o)++] = (char)ch;
        else if (ch == ' ') out[(*o)++] = '+';
        else *o += (size_t)snprintf(out + *o, n - *o, "%%%02X", ch);
    }
    out[*o] = 0;
}

/* 1 when needle is inside the first k bytes of p */
static int has_within(const char *p, size_t k, const char *needle)
{
    size_t m = strlen(needle);
    for (size_t i = 0; i + m <= k; i++)
        if (!memcmp(p + i, needle, m)) return 1;
    return 0;
}

/* a link to the file in an answer's body when it does not come as a redirect */
static int fk_link_in(const char *html, char *out, size_t n)
{
    for (const char *p = html; (p = strstr(p, "https://")) != NULL; p++) {
        size_t k = strcspn(p, "\"' <>");
        if (k >= n || k <= 20) continue;
        if (has_within(p, k, ".fetchio.") || has_within(p + 8, k - 8, "/f/")) {
            memcpy(out, p, k);
            out[k] = 0;
            return 1;
        }
    }
    return resolve_scan_page(html, out, n);
}

static int filekeeper(const char *url, int insecure, const char *pass, char *out, size_t n, resolve_info_t *ri)
{
    char cookie[256], err[160] = "", body[1024];
    int status = 0, ok = 0;
    resolve_fk_t fk;
    char *html = big_alloc(PAGE_MAX_BYTES + 1 + 2 * HTTP_URL_MAX);
    if (!html) return 0;
    char *loc = html + PAGE_MAX_BYTES + 1, *page_url = loc + HTTP_URL_MAX;
    const size_t locn = HTTP_URL_MAX;
    const char *why = NULL;
    /* 1: the share link sets the file's cookie and sends to /download */
    if (!http_call_ex(NULL, NULL, "GET", url, insecure, NULL, NULL, NULL, 0, html, PAGE_MAX_BYTES, &status, loc, locn,
                      cookie, sizeof(cookie), err, sizeof(err))) {
        why = err;
    } else if (status == 404 || strstr(url, "filekeeper.net/download")) {
        why = "filekeeper.net/download is not the file's link: copy the link from the page where you found the file, or the final download button's link after the countdown";
    } else {
        if (status >= 300 && status < 400 && loc[0]) {
            if (!http_url_resolve(url, loc, page_url, locn)) page_url[0] = 0;
            if (page_url[0] && !http_call_ex(url, cookie, "GET", page_url, insecure, NULL, NULL, NULL, 0, html, PAGE_MAX_BYTES, &status,
                                             NULL, 0, NULL, 0, err, sizeof(err)))
                why = err;
        } else {
            snprintf(page_url, locn, "%s", url);
        }
        /* 2: the countdown page */
        if (!why && !resolve_filekeeper_page(html, &fk)) why = "no download countdown in the page (the file may be gone)";
        else if (!why && fk.password && (!pass || !pass[0])) {
            why = "the file has a password: type it on the download's card";
            if (ri) ri->pass = 1;
        }
        else if (!why && fk.captcha) why = "the page asks for a captcha";
    }
    if (!why) {
        log_line("resolve: FileKeeper: waiting %d s, as its page counts down", fk.countdown);
        if (fk.countdown) sleep_ms(fk.countdown * 1000 + 500);
        /* 3: the button's form, posted to the page itself */
        size_t o = 0;
        body[0] = 0;
        form_put(body, sizeof(body), &o, "op", "download2");
        form_put(body, sizeof(body), &o, "id", fk.code);
        form_put(body, sizeof(body), &o, "rand", fk.rand);
        form_put(body, sizeof(body), &o, "referer", fk.referer);
        form_put(body, sizeof(body), &o, "method_free", fk.method);
        form_put(body, sizeof(body), &o, "down_direct", "1");
        if (fk.password) form_put(body, sizeof(body), &o, "password", pass);
        if (!http_call_ex(page_url, cookie, "POST", page_url, insecure, NULL, "application/x-www-form-urlencoded", body, strlen(body), html,
                          PAGE_MAX_BYTES, &status, loc, locn, NULL, 0, err, sizeof(err)))
            why = err;
        else if (status >= 300 && status < 400 && loc[0])
            ok = http_url_resolve(page_url, loc, out, n);
        else
            ok = fk_link_in(html, out, n);
        if (!ok && !why && fk.password) {
            why = "the password is wrong";
            if (ri) ri->pass = 2;
        }
        if (!ok && !why) why = "no file link in the answer to the download button";
    }
    if (ok) {
        char host[128];
        const char *path;
        if (split(out, host, sizeof(host), &path)) log_line("resolve: FileKeeper: the file is at %s", host);
    } else {
        log_line("resolve: FileKeeper: %s (HTTP %d)", why ? why : "failed", status);
        set_why(why);
        out[0] = 0;
    }
    big_free(html);
    return ok;
}

int resolve_link(const char *url, int insecure, const http_opts_t *opts, char *out, size_t n)
{
    return resolve_link_info(url, insecure, opts, out, n, NULL);
}

int resolve_link_info(const char *url, int insecure, const http_opts_t *opts, char *out, size_t n, resolve_info_t *ri)
{
    char host[128], to[128];
    if (ri) memset(ri, 0, sizeof(*ri));
    t_why[0] = 0;
    const char *path, *rest;
    int ok;
    if (!split(url, host, sizeof(host), &path)) return 0;
    if (!strcmp(host, "mediafire.com") && (!strncmp(path, "/file/", 6) || !strncmp(path, "/file_premium/", 14) ||
                                           !strncmp(path, "/download/", 10) || !strncmp(path, "/?", 2)))
        ok = mediafire(url, insecure, opts, out, n);
    else if (!strcmp(host, "1fichier.com") && path[0] == '/' && path[1] == '?' && isalnum((unsigned char)path[2]))
        ok = fichier(path, insecure, opts ? opts->pass : NULL, out, n, ri);
    else if ((!strcmp(host, "mega.nz") || !strcmp(host, "mega.co.nz") || !strcmp(host, "mega.io")) &&
             (!strncmp(path, "/file/", 6) || !strncmp(path, "/#!", 3)))
        ok = mega(url, insecure, out, n, ri);
    else if (!strcmp(host, "filekeeper.net") || !strcmp(host, "www.filekeeper.net"))
        ok = filekeeper(url, insecure, opts ? opts->pass : NULL, out, n, ri);
    else if (!strcmp(host, "akirabox.to") || !strcmp(host, "akirabox.com"))
        ok = akirabox(path, insecure, out, n);
    else if (!strcmp(host, "rootz.so"))
        ok = rootz(url, host, path, insecure, opts, out, n);
    else
        ok = resolve_rewrite(url, out, n);
    if (ok && split(out, to, sizeof(to), &rest)) log_line("resolve: a page of %s, the file is at %s", host, to);
    if (!ok && ri) snprintf(ri->why, sizeof(ri->why), "%s", t_why);
    return ok;
}
