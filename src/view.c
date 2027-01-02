#include "view.h"
#include "bs.h"
#include "dl.h"
#include "errtr.h"
#include "exhistory.h"
#include "fs.h"
#include "history.h"
#include "http.h"
#include "json.h"
#include "log.h"
#include "settings.h"
#include "theme.h"
#include "ui_text.h"
#include "util.h"
#include "version.h"
#include "viewkey.h"
#include "webio.h"
#include "view_page.h" /* the page and its themes, compressed, by tools/embed_view.py */

#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define HEAD_MAX   8192
#define HEAD_MS    1500 /* a browser also opens connections it never uses: they must not hold the others long */
#define TRIES_MAX  5
#define LOCK_MS    (5 * 60 * 1000)

static struct {
    int fd;
    pthread_t thread;
    volatile int running;
    char dir[256];
    long long started;
    char last_bad[64];
    int tries;
    long long locked_until;
} g = { .fd = -1 };

/* ---- the page: decompressed straight into the connection (the service has little memory: no copy of it is kept) */

typedef struct {
    bs_t b;
    const unsigned char *p;
    size_t left;
} mem_t;

static long mem_read(bs_t *b, uint8_t *buf, size_t n)
{
    mem_t *m = (mem_t *)b;
    if (n > m->left) n = m->left;
    memcpy(buf, m->p, n);
    m->p += n;
    m->left -= n;
    return (long)n;
}

static void mem_close(bs_t *b) { (void)b; } /* on the stack */

static int send_part(int fd, const view_part_t *v)
{
    if (!v->len) return 1;
    mem_t m = { .b = { .read = mem_read, .close = mem_close }, .p = v->z, .left = v->zlen };
    bs_t *in = inflate_open(&m.b);
    if (!in) return 0;
    static unsigned char buf[16384];
    long r;
    int ok = 1;
    while (ok && (r = in->read(in, buf, sizeof(buf))) > 0) ok = write_all(fd, buf, (size_t)r);
    bs_close(in);
    return ok;
}

static void send_page(int fd)
{
    theme_init(g.dir); /* chosen in the app: read again each time */
    int th = theme_get();
    const view_part_t *part[5] = { &VIEW_PAGE[0], &VIEW_CSS[th], &VIEW_PAGE[1], &VIEW_JS[th], &VIEW_PAGE[2] };
    size_t len = 0;
    for (int i = 0; i < 5; i++) len += part[i]->len;
    char hdr[256];
    int n = snprintf(hdr, sizeof(hdr),
                     "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %zu\r\nCache-Control: no-store\r\n"
                     "Referrer-Policy: no-referrer\r\nConnection: close\r\n\r\n", len);
    if (!write_all(fd, hdr, (size_t)n)) return;
    for (int i = 0; i < 5; i++)
        if (!send_part(fd, part[i])) return;
}

/* ---- who may look */

enum { MAY, NO_CODE, WAIT };

static int may_look(const char *head)
{
    if (!settings_guard_on()) return MAY;
    char given[200] = "", key[VIEWKEY_LEN + 1], code[16];
    if (!password_given(head, given, sizeof(given)) || !given[0]) return NO_CODE;
    viewkey_read(g.dir, key, code, sizeof(code));
    if (key[0] && !strcmp(given, key)) return MAY;
    /* The code has 4 digits, and here nothing can show a new one after wrong tries: 5 different wrong codes, 5 minutes
     * with no code taken. A saved key goes on working meanwhile. */
    long long now = now_ms();
    if (now < g.locked_until) return WAIT;
    if (code[0] && !strcmp(given, code)) {
        g.tries = 0;
        g.last_bad[0] = 0;
        return MAY;
    }
    if (strncmp(given, g.last_bad, sizeof(g.last_bad) - 1) != 0) {
        snprintf(g.last_bad, sizeof(g.last_bad), "%s", given);
        if (++g.tries >= TRIES_MAX) {
            g.tries = 0;
            g.locked_until = now + LOCK_MS;
            log_line("view: %d different wrong codes, no code is taken for 5 minutes", TRIES_MAX);
            return WAIT;
        }
    }
    return NO_CODE;
}

/* The host must be an address, so a name pointed at the console (DNS rebinding) is not taken for our page. Another origin
 * is only let in when it is the app's own page on this same console; extra then gets the headers its browser wants. */
static int from_our_page(const char *head, char *extra, size_t n)
{
    char host[128], origin[160], app[192], own[192];
    size_t len = strlen(head);
    extra[0] = 0;
    if (!http_header(head, len, "Host", host, sizeof(host)) || !host[0]) return 0;
    char *colon = strchr(host, ':');
    if (colon) *colon = 0;
    if (host[strspn(host, "0123456789.")] != 0 && strcmp(host, "localhost") != 0) return 0;
    if (!http_header(head, len, "Origin", origin, sizeof(origin))) return 1;
    snprintf(own, sizeof(own), "http://%s:%d", host, PSDM_VIEW_PORT);
    if (!strcasecmp(origin, own)) return 1;
    snprintf(app, sizeof(app), "http://%s:%d", host, PSDM_PORT);
    if (strcasecmp(origin, app) != 0) return 0;
    snprintf(extra, n, "Access-Control-Allow-Origin: %s\r\nAccess-Control-Allow-Headers: Authorization\r\n"
                       "Access-Control-Max-Age: 600\r\nVary: Origin\r\n", app);
    return 1;
}

static void send_state(int fd, const char *extra)
{
    char key[VIEWKEY_LEN + 1], code[16];
    jb_t b;
    theme_init(g.dir);
    viewkey_read(g.dir, key, code, sizeof(code));
    jb_init(&b);
    jb_printf(&b, "{\"view\":true,\"view_key\":\"%s\",\"version\":\"%s\",\"build\":%d,\"lang\":\"%s\",\"theme\":\"%s\",\"uptime\":%lld,", key,
              PSDM_VERSION, PSDM_BUILD, ui_lang_code(), theme_name(theme_get()), (now_ms() - g.started) / 1000);
    dl_state_json(&b);
    jb_printf(&b, ",");
    settings_json(&b);
    jb_printf(&b, ",");
    fs_job_json(&b);
    jb_printf(&b, "}");
    respond_json_x(fd, 200, extra, &b);
    jb_free(&b);
}

static int read_head(int fd, char *head)
{
    size_t n = 0;
    long long end = now_ms() + HEAD_MS, left;
    struct pollfd p = { fd, POLLIN, 0 };
    while (n < HEAD_MAX - 1 && (left = end - now_ms()) > 0 && poll(&p, 1, (int)left) > 0) {
        ssize_t r = read(fd, head + n, HEAD_MAX - 1 - n);
        if (r <= 0) return 0;
        n += (size_t)r;
        head[n] = 0;
        if (strstr(head, "\r\n\r\n")) return 1;
    }
    return 0;
}

static void handle(int fd)
{
    static char head[HEAD_MAX];
    char method[8], target[512], extra[400];
    if (!read_head(fd, head)) return;
    if (sscanf(head, "%7s %511s", method, target) != 2) {
        respond(fd, 400, "text/plain", NULL, "bad request", 11);
        return;
    }
    char *query = strchr(target, '?');
    if (query) *query++ = 0;
    if (!strcmp(target, "/ping")) {
        respond(fd, 200, "text/plain", "Access-Control-Allow-Origin: *\r\n", "ps4dm-view", 10);
        return;
    }
    if (!from_our_page(head, extra, sizeof(extra))) {
        respond(fd, 403, "text/plain", NULL, "only the page itself may use the API", 36);
        return;
    }
    if (!strcmp(method, "OPTIONS")) {
        respond(fd, 200, "text/plain", extra, NULL, 0);
        return;
    }
    if (strcmp(method, "GET") != 0) {
        respond(fd, 405, "text/plain", extra, "only to look at: open the app to change something", 49);
        return;
    }
    if (!strcmp(target, "/") || !strcmp(target, "/index.html")) {
        send_page(fd);
        return;
    }
    if (send_font(fd, target)) return;
    if (!strncmp(target, "/api/", 5)) {
        int may = may_look(head);
        if (may != MAY) {
            respond(fd, may == WAIT ? 429 : 401, "text/plain", extra, "password needed", 15);
            return;
        }
    }
    if (!strcmp(target, "/api/state")) {
        send_state(fd, extra);
    } else if (!strcmp(target, "/api/pkg/icon")) {
        send_pkg_icon(fd, query ? query : "", extra);
    } else if (!strcmp(target, "/api/history") || !strcmp(target, "/api/extractions") || !strcmp(target, "/api/errtr")) {
        jb_t b;
        jb_init(&b);
        if (target[5] == 'h') history_json(&b);
        else if (target[6] == 'x') exhist_json(&b);
        else err_tr_json(&b);
        respond_json_x(fd, 200, extra, &b);
        jb_free(&b);
    } else {
        respond(fd, 404, "text/plain", extra, "not found", 9);
    }
}

static int open_listener(void)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    if (fd < 0) return -1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons(PSDM_VIEW_PORT);
    sin.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&sin, sizeof(sin)) != 0 || listen(fd, 16) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static void *server(void *arg)
{
    (void)arg;
    int said = 0;
    while (g.running) {
        if (g.fd < 0) {
            /* taken by the service this one replaces, or the network is down (rest mode): again in a second */
            g.fd = open_listener();
            if (g.fd < 0) {
                if (!said) log_line("view: cannot listen on port %d yet (%s)", PSDM_VIEW_PORT, strerror(errno));
                said = 1;
                for (int i = 0; i < 4 && g.running; i++) sleep_ms(250);
                continue;
            }
            log_line("view: following page on port %d", PSDM_VIEW_PORT);
            said = 0;
        }
        struct pollfd p = { g.fd, POLLIN, 0 };
        int r = poll(&p, 1, 500);
        if (r == 0) continue;
        int c = r > 0 ? accept(g.fd, NULL, NULL) : -1;
        if (c < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == ECONNABORTED) continue;
            log_line("view: listening socket lost (%s), reopening", strerror(errno));
            close(g.fd);
            g.fd = -1;
            sleep_ms(500);
            continue;
        }
        struct timeval tv = { 4, 0 }; /* a phone that left the network does not hold the thread */
        setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        handle(c);
        close(c);
    }
    if (g.fd >= 0) close(g.fd);
    g.fd = -1;
    return NULL;
}

int view_start(const char *state_dir)
{
    snprintf(g.dir, sizeof(g.dir), "%s", state_dir);
    g.started = now_ms();
    g.running = 1;
    if (!thread_start(&g.thread, server, NULL, "view")) g.running = 0;
    return g.running;
}

void view_stop(void)
{
    if (!g.running) return;
    g.running = 0;
    pthread_join(g.thread, NULL);
}
