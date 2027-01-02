#include "webio.h"
#include "fs.h"
#include "http.h"
#include "pkg.h"
#include "util.h"
#include "log.h"
#ifndef PS4DM_APP
#include "web_fonts.h"
#endif

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

int write_all(int fd, const void *buf, size_t len)
{
    const char *p = buf;
    while (len > 0) {
        ssize_t w = write(fd, p, len);
        if (w <= 0) return 0;
        p += w;
        len -= (size_t)w;
    }
    return 1;
}

void respond(int fd, int code, const char *type, const char *extra, const void *body, size_t len)
{
    char hdr[768];
    const char *text = code == 200 ? "OK" : code == 401 ? "Unauthorized" : code == 403 ? "Forbidden" : code == 404 ? "Not Found" : code == 405 ? "Method Not Allowed" : code == 409 ? "Conflict" : code == 429 ? "Too Many Requests" : code == 503 ? "Service Unavailable" : "Bad Request";
    int n = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\n"
                     "%sConnection: close\r\n\r\n",
                     code, text, type, len, extra ? extra : "");
    write_all(fd, hdr, (size_t)n);
    if (len) write_all(fd, body, len);
}

void respond_json_x(int fd, int code, const char *extra, jb_t *b)
{
    if (b->failed) respond(fd, 500, "text/plain", extra, "out of memory", 13);
    else respond(fd, code, "application/json", extra, b->buf, b->len);
}

void respond_json(int fd, int code, jb_t *b)
{
    respond_json_x(fd, code, NULL, b);
}

/* The value of key in a query string, URL-decoded */
int query_get(const char *query, const char *key, char *out, size_t cap)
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

/* "Authorization: Basic ..." carries user:password in base64; the user name is not looked at */
int password_given(const char *head, char *pass, size_t n)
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

void send_pkg_icon(int fd, const char *query, const char *extra)
{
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
        long long sz = file_size_of(full); /* its own size: the background service has ~10 MB in all */
        if (sz > 0 && sz <= 1024 * 1024) img = malloc((size_t)sz);
        if (img) len = fread(img, 1, (size_t)sz, ic);
        fclose(ic);
    }
    if (img && len > 8) respond(fd, 200, "image/png", extra, img, len);
    else respond(fd, 404, "text/plain", extra, "no icon", 7);
    free(img);
}

/* the Anime page's scene: the app's files, as the letters. The background service does not have them: its page does without */
#if defined(PS4DM_APP)
#define SCENE "/app0/assets/videos/cena-"
#elif !defined(PS4DM_ORBIS)
#define SCENE "web/cena/"
#endif
static int send_scene(int fd, const char *target)
{
    static const char *const NAME[] = { "anime.js", "anime-1.png", "anime-2.png" };
    if (strncmp(target, "/cena/", 6) != 0) return 0;
#ifdef SCENE
    for (size_t i = 0; i < sizeof(NAME) / sizeof(NAME[0]); i++) {
        if (strcmp(target + 6, NAME[i]) != 0) continue;
        char path[80];
        snprintf(path, sizeof(path), SCENE "%s", NAME[i]);
        const long long size = file_size_of(path);
        FILE *f = size > 0 && size <= 4 << 20 ? fopen(path, "rb") : NULL;
        char *b = f ? malloc((size_t)size) : NULL;
        const int ok = b && fread(b, 1, (size_t)size, f) == (size_t)size;
        if (f) fclose(f);
        if (ok) respond(fd, 200, i ? "image/png" : "text/javascript; charset=utf-8", NULL, b, (size_t)size);
        else log_line("web: the page's scene was not read (%s)", path);
        free(b);
        if (ok) return 1;
    }
#else
    (void)NAME;
#endif
    respond(fd, 404, "text/plain", NULL, "not found", 9);
    return 1;
}

#ifdef PS4DM_APP
/* the app reads them from its package (tools/build-ps4.sh puts them there): the program must stay small. Without the file the
 * page uses the letters of the phone or PC. */
int send_font(int fd, const char *target)
{
    static const char *const NAME[] = { "saira.woff", "saira-italic.woff", "chakra-500.woff", "chakra-600.woff", "chakra-700.woff", "urbanist.woff", "cormorant.woff", "jost.woff" };
    if (strncmp(target, "/fontes/", 8) != 0) return send_scene(fd, target);
    for (size_t i = 0; i < sizeof(NAME) / sizeof(NAME[0]); i++) {
        if (strcmp(target + 8, NAME[i]) != 0) continue;
        char path[80];
        snprintf(path, sizeof(path), "/app0/assets/videos/%s", NAME[i]);
        FILE *f = fopen(path, "rb");
        const size_t cap = 128 * 1024;
        char *b = f ? malloc(cap) : NULL;
        size_t n = b ? fread(b, 1, cap, f) : 0;
        if (f) fclose(f);
        if (n > 4 && !memcmp(b, "wOFF", 4)) respond(fd, 200, "font/woff", NULL, b, n);
        else {
            static int said;
            if (!said++) log_line("web: the page's letters were not read (%s)", path);
            respond(fd, 404, "text/plain", NULL, "not found", 9);
        }
        free(b);
        return 1;
    }
    return 0;
}
#else
int send_font(int fd, const char *target)
{
    for (size_t i = 0; i < sizeof(WEB_FONTS) / sizeof(WEB_FONTS[0]); i++)
        if (!strcmp(target, WEB_FONTS[i].path)) { respond(fd, 200, "font/woff", NULL, WEB_FONTS[i].data, WEB_FONTS[i].len); return 1; }
    return send_scene(fd, target);
}
#endif
