#define _GNU_SOURCE
/* The real download engine over the host HTTP client, against a small server written here. The
 * server can refuse ranges, cut connections, limit how many it takes at once, answer slowly, redirect
 * and change the file between runs. */

#include "dl.h"
#include "fs.h"
#include "history.h"
#include "http.h"
#include "json.h"
#include "log.h"
#include "settings.h"
#include "util.h"

#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#define FILE_SIZE (12LL * 1024 * 1024 + 777)

static long long g_size = FILE_SIZE; /* what the server serves */
static int g_checks, g_failures;
static char g_root[256], g_state[300], g_dl_dir[300];
static int g_port;

/* What the server does */
static struct {
    pthread_mutex_t lock;
    int ranges;          /* answer Range requests with 206 */
    int max_conns;       /* more at once get 429; 0 for no limit */
    int cut_left;        /* responses still to cut short */
    long long cut_after; /* bytes sent before a cut */
    int slow_us;         /* pause per 8 KB sent */
    int seed;            /* the file's content and ETag */
    int peak;            /* the most answered at once */
    int open;            /* connections being answered */
    long long sent;      /* body bytes sent in total */
    int leaked, right;   /* requests to the other host with the login, and as they should be */
    int once;                 /* /once: times the page was asked (it gives the file link only the first time) */
} S = { .lock = PTHREAD_MUTEX_INITIALIZER, .ranges = 1 };

static void check(int ok, const char *what)
{
    g_checks++;
    if (!ok) {
        g_failures++;
        printf("FAIL: %s\n", what);
    }
}

static unsigned char byte_at(long long i, int seed)
{
    return (unsigned char)((i * 131 + (i >> 9) + seed * 7) & 0xFF);
}

static void send_all(int fd, const char *p, size_t n)
{
    while (n) {
        ssize_t w = send(fd, p, n, MSG_NOSIGNAL);
        if (w <= 0) return;
        p += w;
        n -= (size_t)w;
    }
}

static void *serve_one(void *arg)
{
    int fd = (int)(long)arg;
    char req[2048] = "", path[512] = "", hdr[512];
    size_t got = 0;
    while (got < sizeof(req) - 1 && !strstr(req, "\r\n\r\n")) {
        ssize_t r = recv(fd, req + got, sizeof(req) - 1 - got, 0);
        if (r <= 0) break;
        got += (size_t)r;
        req[got] = 0;
    }
    sscanf(req, "GET %511s", path);
    /* /needs wants the login headers; /leak counts requests that carry them where they must not go */
    int logged = strstr(req, "\r\nCookie: s=1; t=2\r\n") && strstr(req, "\r\nAuthorization: Bearer abc\r\n") &&
                 strstr(req, "\r\nUser-Agent: Test/1\r\n") && strstr(req, "\r\nReferer: http://127.0.0.1/page?x=1\r\n");
    int leaks = strstr(req, "Cookie:") || strstr(req, "Authorization:") || strstr(req, "page?x=1");
    pthread_mutex_lock(&S.lock);
    if (!strncmp(path, "/files/leak", 11) && leaks) S.leaked++;
    if (!strncmp(path, "/files/leak", 11) && strstr(req, "\r\nReferer: http://127.0.0.1/\r\n") && strstr(req, "Test/1")) S.right++;
    pthread_mutex_unlock(&S.lock);
    if (!strncmp(path, "/needs", 6) && !logged) {
        const char *m = "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send_all(fd, m, strlen(m));
        close(fd);
        return NULL;
    }
    /* /once: a site's page that leads to the file the first time, then refuses (MediaFire, 21/12) */
    if (!strncmp(path, "/once", 5)) {
        pthread_mutex_lock(&S.lock);
        int first = S.once++ == 0;
        pthread_mutex_unlock(&S.lock);
        int k = first ? snprintf(hdr, sizeof(hdr), "HTTP/1.1 302 Found\r\nLocation: /files/game.bin?sig=once\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
                      : snprintf(hdr, sizeof(hdr), "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        send_all(fd, hdr, (size_t)k);
        close(fd);
        return NULL;
    }
    if (!strncmp(path, "/huge", 5)) { /* 0.0.136: a 10.6 GB file; only its size matters */
        int k = snprintf(hdr, sizeof(hdr), "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes 0-0/10630044057\r\nContent-Length: 1\r\n"
                         "Content-Disposition: attachment; filename=\"huge.rar\"\r\nConnection: close\r\n\r\nR");
        send_all(fd, hdr, (size_t)k);
        close(fd);
        return NULL;
    }
    if (!strncmp(path, "/away", 5)) {
        int k = snprintf(hdr, sizeof(hdr), "HTTP/1.1 302 Found\r\nLocation: http://localhost:%d/files/leak.bin\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", g_port);
        send_all(fd, hdr, (size_t)k);
        close(fd);
        return NULL;
    }
    pthread_mutex_lock(&S.lock);
    int seed = S.seed, ranges = S.ranges, slow = S.slow_us, full = S.max_conns && S.open >= S.max_conns;
    long long cut = -1;
    if (!full) {
        S.open++;
        if (S.open > S.peak) S.peak = S.open;
        if (S.cut_left > 0) {
            S.cut_left--;
            cut = S.cut_after;
        }
    }
    pthread_mutex_unlock(&S.lock);

    if (full) {
        const char *m = "HTTP/1.1 429 Too Many Requests\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send_all(fd, m, strlen(m));
        close(fd);
        return NULL;
    }
    if (!strncmp(path, "/redirect", 9)) {
        int n = snprintf(hdr, sizeof(hdr), "HTTP/1.1 302 Found\r\nLocation: /files/game.bin?sig=abc\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        send_all(fd, hdr, (size_t)n);
    } else if (!strncmp(path, "/page", 5) || !strncmp(path, "/untyped", 8) || !strncmp(path, "/blocked", 8)) {
        const char *body = "<!DOCTYPE html><html><body>press the button</body></html>";
        int n = snprintf(hdr, sizeof(hdr), "HTTP/1.1 %s\r\n%sContent-Length: %zu\r\nConnection: close\r\n\r\n%s",
                         path[1] == 'b' ? "403 Forbidden" : "200 OK", path[1] == 'u' ? "" : "Content-Type: text/html; charset=utf-8\r\n",
                         strlen(body), body);
        send_all(fd, hdr, (size_t)n);
    } else {
        const char *type = !strncmp(path, "/script", 7) ? "Content-Type: text/html\r\n" : "";
        /* 0.16.59: a PKG renamed by a group: its name says nothing, its head has the content id */
        int ph = !strncmp(path, "/pkghead", 8);
        static const char head_cid[] = "EP0000-CUSA00042_00-RENAMEDBYGROUP00";
        long long start = 0, end = g_size - 1;
        int partial = 0;
        char *r = strcasestr(req, "\r\nRange: bytes=");
        if (r && ranges) {
            start = strtoll(r + 15, &r, 10);
            if (*r == '-' && r[1] >= '0' && r[1] <= '9') end = strtoll(r + 1, NULL, 10);
            if (end >= g_size) end = g_size - 1;
            partial = 1;
        }
        int n;
        if (partial)
            n = snprintf(hdr, sizeof(hdr), "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes %lld-%lld/%lld\r\n"
                         "Content-Length: %lld\r\nETag: \"v%d\"\r\nContent-Disposition: attachment; filename=\"%s\"\r\n"
                         "%sConnection: close\r\n\r\n", start, end, g_size, end - start + 1, seed, ph ? "jogo_top_final.pkg" : "game.bin", type);
        else
            n = snprintf(hdr, sizeof(hdr), "HTTP/1.1 200 OK\r\nContent-Length: %lld\r\nETag: \"v%d\"\r\n"
                         "Content-Disposition: attachment; filename=\"game.bin\"\r\n%sConnection: close\r\n\r\n", g_size, seed, type);
        send_all(fd, hdr, (size_t)n);
        char buf[4096];
        long long sent = 0;
        for (long long i = start; i <= end;) {
            size_t k = 0;
            while (k < sizeof(buf) && i <= end) {
                unsigned char c = byte_at(i, seed);
                if (ph && i < 4) c = (unsigned char)"\x7f" "CNT"[i];
                else if (ph && i >= 0x40 && i < 0x40 + 36) c = (unsigned char)head_cid[i - 0x40];
                buf[k++] = (char)c;
                i++;
            }
            if (cut >= 0 && sent + (long long)k > cut) break;
            ssize_t w = send(fd, buf, k, MSG_NOSIGNAL);
            if (w <= 0) break;
            sent += w;
            if (slow) usleep((useconds_t)slow);
        }
        pthread_mutex_lock(&S.lock);
        S.sent += sent;
        pthread_mutex_unlock(&S.lock);
    }
    pthread_mutex_lock(&S.lock);
    S.open--;
    pthread_mutex_unlock(&S.lock);
    close(fd);
    return NULL;
}

static void *server_main(void *arg)
{
    int ls = (int)(long)arg;
    for (;;) {
        int c = accept(ls, NULL, NULL);
        if (c < 0) continue;
        pthread_t t;
        if (pthread_create(&t, NULL, serve_one, (void *)(long)c) == 0) pthread_detach(t);
        else close(c);
    }
    return NULL;
}

static int start_server(void)
{
    int ls = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in sin;
    socklen_t len = sizeof(sin);
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(ls, (struct sockaddr *)&sin, sizeof(sin)) != 0 || listen(ls, 64) != 0) return 0;
    getsockname(ls, (struct sockaddr *)&sin, &len);
    g_port = ntohs(sin.sin_port);
    pthread_t t;
    return pthread_create(&t, NULL, server_main, (void *)(long)ls) == 0;
}

/* ---- reading the engine through dl_state_json, as the page does ---- */

typedef struct {
    char state[16], name[256], error[192];
    long long done, size;
    int accepted, refused, found, page;
} view_t;

static view_t view(int id)
{
    view_t v;
    jb_t b;
    const char *p, *item;
    memset(&v, 0, sizeof(v));
    jb_init(&b);
    jb_printf(&b, "{");
    dl_state_json(&b);
    jb_printf(&b, "}");
    for (p = json_get(b.buf, "downloads"); p && (p = json_next(p, &item)) != NULL;) {
        if (json_num(item, "id", 0) != id) continue;
        v.found = 1;
        json_str(item, "state", v.state, sizeof(v.state));
        json_str(item, "name", v.name, sizeof(v.name));
        json_str(item, "error", v.error, sizeof(v.error));
        v.done = json_num(item, "done", 0);
        v.size = json_num(item, "size", 0);
        v.page = json_bool(item, "page_error", 0);
        v.accepted = (int)json_num(item, "accepted", 0);
        v.refused = (int)json_num(item, "refused", 0);
    }
    jb_free(&b);
    return v;
}

/* Waits until the download leaves the queued/running states, or reaches `until` bytes */
static view_t wait_for(int id, long long until)
{
    view_t v;
    for (int i = 0; i < 3000; i++) {
        v = view(id);
        if (!v.found) return v;
        if (until > 0 && v.done >= until) return v;
        if (until <= 0 && strcmp(v.state, "queued") && strcmp(v.state, "running")) return v;
        sleep_ms(10);
    }
    printf("timeout waiting for download %d (%s, %lld)\n", id, v.state, v.done);
    return v;
}

static void wait_state(int id, const char *state)
{
    for (int i = 0; i < 1000 && strcmp(view(id).state, state); i++) sleep_ms(10);
}

static int file_matches(const char *name, int seed)
{
    char path[600];
    snprintf(path, sizeof(path), "%s/%s", g_dl_dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    long long i = 0;
    int c, ok = 1;
    while ((c = fgetc(f)) != EOF) {
        if ((unsigned char)c != byte_at(i, seed)) ok = 0;
        i++;
    }
    fclose(f);
    return ok && i == g_size;
}

static int exists_in_dl(const char *name)
{
    char path[600];
    struct stat st;
    snprintf(path, sizeof(path), "%s/%s", g_dl_dir, name);
    return stat(path, &st) == 0;
}

static void remove_file(const char *name)
{
    char path[600];
    snprintf(path, sizeof(path), "%s/%s", g_dl_dir, name);
    unlink(path);
}

static void server(int ranges, int max_conns, int cuts, int slow_us)
{
    pthread_mutex_lock(&S.lock);
    S.ranges = ranges;
    S.max_conns = max_conns;
    S.cut_left = cuts;
    S.cut_after = 300 * 1024;
    S.slow_us = slow_us;
    S.sent = 0;
    pthread_mutex_unlock(&S.lock);
}

static int add(const char *path, int conns)
{
    char url[128], err[192];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d%s", g_port, path);
    int id = dl_add(url, g_dl_dir, "", conns, 0, NULL, err, sizeof(err));
    if (!id) printf("dl_add failed: %s\n", err);
    return id;
}

/* ---- tests ---- */

static void test_dl_ranges_eight_connections_file_matches(void)
{
    /* arrange */
    server(1, 0, 0, 200);
    /* act */
    int id = add("/files/game.bin", 8);
    view_t v = wait_for(id, 0);
    /* assert */
    check(!strcmp(v.state, "done"), "8 connections: done");
    check(!strcmp(v.name, "game.bin") && file_matches("game.bin", 0), "8 connections: name from Content-Disposition, bytes match");
    check(v.accepted == 8, "8 connections: all 8 used at once");
    check(!exists_in_dl("game.bin.part") && !exists_in_dl("game.bin.part.json"), "8 connections: temporary files gone");
    dl_remove(id);
    remove_file("game.bin");
}

static void test_dl_no_ranges_one_connection_file_matches(void)
{
    /* arrange */
    server(0, 0, 0, 0);
    /* act */
    int id = add("/files/game.bin", 8);
    view_t v = wait_for(id, 0);
    /* assert */
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), "no ranges: done over one connection");
    check(v.accepted == 1, "no ranges: one connection");
    dl_remove(id);
    remove_file("game.bin");
}

static void test_dl_server_limits_connections_goes_on_with_accepted(void)
{
    /* arrange */
    server(1, 2, 0, 300);
    /* act */
    int id = add("/files/game.bin", 8);
    view_t v = wait_for(id, 0);
    /* assert */
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), "limit of 2: done and bytes match");
    check(v.refused > 0 && v.accepted <= 2, "limit of 2: refused connections counted");
    dl_remove(id);
    remove_file("game.bin");
}

static void test_dl_cut_connections_retry_file_matches(void)
{
    /* arrange */
    server(1, 0, 12, 100);
    /* act */
    int id = add("/files/game.bin", 4);
    view_t v = wait_for(id, 0);
    /* assert */
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), "cut connections: retried and bytes match");
    dl_remove(id);
    remove_file("game.bin");
}

static void test_dl_redirect_followed_file_matches(void)
{
    /* arrange */
    server(1, 0, 0, 0);
    /* act */
    int id = add("/redirect", 4);
    view_t v = wait_for(id, 0);
    /* assert */
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), "redirect: followed, bytes match");
    dl_remove(id);
    remove_file("game.bin");
}

static void test_dl_pause_restart_resume_keeps_what_was_done(void)
{
    /* arrange */
    server(1, 0, 0, 4000);
    int id = add("/files/game.bin", 4);
    view_t mid = wait_for(id, FILE_SIZE / 3);
    dl_pause(id);
    wait_state(id, "paused");
    /* act: the payload stops and starts again, then the user resumes */
    dl_stop();
    dl_init(g_state);
    view_t loaded = view(id);
    server(1, 0, 0, 0);
    dl_resume(id);
    view_t v = wait_for(id, 0);
    /* assert */
    check(mid.done >= FILE_SIZE / 3 && !strcmp(loaded.state, "paused") && loaded.done > 0,
          "resume: the paused download came back with its progress");
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), "resume: done and bytes match");
    check(S.sent < FILE_SIZE - loaded.done / 2, "resume: what was done was not downloaded again");
    dl_remove(id);
    remove_file("game.bin");
}

/* 0.16.58: the link box found the file behind a page; the download uses that file link, not the page again */
static void test_dl_reuses_the_link_box_file_link(void)
{
    /* arrange */
    server(1, 0, 0, 0);
    pthread_mutex_lock(&S.lock);
    S.once = 0;
    pthread_mutex_unlock(&S.lock);
    char url[128];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/once", g_port);
    check(dl_linkcheck_start(url), "link box reuse: check started");
    int done = 0;
    for (int i = 0; i < 100 && !done; i++) {
        jb_t b;
        jb_init(&b);
        dl_linkcheck_json(&b);
        done = !b.failed && strstr(b.buf, "\"state\":\"done\"") != NULL;
        jb_free(&b);
        if (!done) usleep(50000);
    }
    check(done, "link box reuse: check finished");
    /* act */
    int id = add("/once", 4);
    view_t v = wait_for(id, 0);
    /* assert */
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), "link box reuse: done from the file link, bytes match");
    pthread_mutex_lock(&S.lock);
    int asked = S.once;
    pthread_mutex_unlock(&S.lock);
    check(asked == 1, "link box reuse: the page was asked only once (by the link box)");
    dl_remove(id);
    remove_file("game.bin");
}

/* 0.16.59: the smart install queue knows a renamed .pkg that is still downloading by the title id in its head */
static void test_dl_pending_name_reads_a_renamed_pkg_head(void)
{
    /* arrange */
    server(1, 0, 0, 3000);
    int id = add("/pkghead", 2);
    wait_for(id, 256 * 1024);
    /* act */
    int by_head = 0;
    for (int i = 0; i < 40 && !by_head; i++) {
        by_head = dl_pending_name("CUSA00042");
        if (!by_head) usleep(50000);
    }
    int other = dl_pending_name("CUSA00043");
    dl_pause(id);
    int paused = 0; /* 0.16.59: paused, it is "stalled" (2): its updates/DLCs still wait for it */
    for (int i = 0; i < 40 && paused != 2; i++) {
        paused = dl_pending_name("CUSA00042");
        if (paused != 2) usleep(50000);
    }
    /* assert */
    check(by_head == 1, "renamed pkg: still downloading, known by the title id in its head");
    check(!other, "renamed pkg: another title id is not it");
    check(paused == 2, "renamed pkg: paused, it is told apart from one still going");
    dl_remove(id);
    remove_file("jogo_top_final.pkg");
    server(1, 0, 0, 0);
    int gone = 0; /* the removal stops the download's thread first */
    for (int i = 0; i < 60 && !gone; i++) {
        gone = !dl_pending_name("CUSA00042");
        if (!gone) usleep(50000);
    }
    check(gone, "renamed pkg: removed, no longer on its way");
}

static void test_dl_file_changed_on_server_starts_over(void)
{
    /* arrange */
    server(1, 0, 0, 4000);
    int id = add("/files/game.bin", 4);
    wait_for(id, FILE_SIZE / 3);
    dl_pause(id);
    wait_state(id, "paused");
    /* act */
    pthread_mutex_lock(&S.lock);
    S.seed = 5;
    pthread_mutex_unlock(&S.lock);
    server(1, 0, 0, 0);
    dl_resume(id);
    view_t v = wait_for(id, 0);
    /* assert */
    check(!strcmp(v.state, "done") && file_matches("game.bin", 5), "changed file: started over, new bytes match");
    dl_remove(id);
    remove_file("game.bin");
    S.seed = 0;
}

static void test_dl_paused_part_holds_the_extraction_but_not_the_files(void)
{
    /* arrange */
    server(1, 0, 0, 4000);
    int id = add("/files/game.bin", 2);
    wait_for(id, FILE_SIZE / 4);
    /* act */
    dl_pause(id);
    wait_state(id, "paused");
    /* assert */
    check(dl_waiting_path(g_dl_dir), "a paused download keeps its folder waiting (its archive parts are not all there)");
    check(!dl_busy_path(g_dl_dir), "but the file manager may still touch the folder");
    dl_remove(id);
    check(!dl_waiting_path(g_dl_dir), "removed: nothing waits");
    remove_file("game.bin");
}

static void test_dl_cancel_deletes_temporary_files(void)
{
    /* arrange */
    server(1, 0, 0, 4000);
    int id = add("/files/game.bin", 4);
    wait_for(id, 1024 * 1024);
    int part_existed = exists_in_dl("game.bin.part");
    /* act */
    dl_remove(id);
    for (int i = 0; i < 500 && view(id).found; i++) sleep_ms(10);
    /* assert */
    check(part_existed, "cancel: the part file existed while running");
    check(!view(id).found, "cancel: left the list");
    check(!exists_in_dl("game.bin.part") && !exists_in_dl("game.bin.part.json"), "cancel: temporary files deleted");
}

static void hist_state(int id, char *state, char *path)
{
    jb_t b;
    const char *p, *item;
    state[0] = path[0] = 0;
    jb_init(&b);
    history_json(&b);
    for (p = json_get(b.buf, "history"); p && (p = json_next(p, &item)) != NULL;)
        if (json_num(item, "id", 0) == id) {
            json_str(item, "state", state, 16);
            json_str(item, "path", path, 600);
        }
    jb_free(&b);
}

static void test_history_move_delete_cancel_follow_the_file(void)
{
    /* arrange */
    char state[16], path[600], err[192], want[600];
    server(1, 0, 0, 0);
    int id = add("/files/game.bin", 4);
    wait_for(id, 0);
    snprintf(path, sizeof(path), "%s/game.bin", g_dl_dir);
    /* act + assert */
    fs_rename(path, "renamed.bin", err, sizeof(err));
    history_init(g_state);
    hist_state(id, state, path);
    snprintf(want, sizeof(want), "%s/renamed.bin", g_dl_dir);
    check(!strcmp(state, "done") && !strcmp(path, want), "history: follows a rename and survives a restart");
    const char *file[] = { want };
    fs_paste(1, file, 1, g_root, err, sizeof(err));
    sleep_ms(300);
    hist_state(id, state, path);
    snprintf(want, sizeof(want), "%s/renamed.bin", g_root);
    check(!strcmp(state, "done") && !strcmp(path, want), "history: follows a move");
    fs_delete(file, 1, err, sizeof(err));
    sleep_ms(300);
    hist_state(id, state, path);
    check(!strcmp(state, "deleted"), "history: a deleted file is shown as deleted");
    server(1, 0, 0, 4000);
    int id2 = add("/files/game.bin", 2);
    wait_for(id2, 1024 * 1024);
    dl_remove(id2);
    for (int i = 0; i < 500 && view(id2).found; i++) sleep_ms(10);
    hist_state(id2, state, path);
    check(!strcmp(state, "cancelled"), "history: a cancelled download is shown as cancelled");
    server(1, 0, 0, 0);
    int id3 = add("/files/game.bin", 4);
    wait_for(id3, 0);
    remove_file("game.bin");
    hist_state(id3, state, path);
    check(!strcmp(state, "missing"), "history: a file removed by something else is missing");
    check(history_remove(id3) && !history_remove(id3), "history: a record is dropped once");
}

static void test_dl_page_link_refused_keeps_part(void)
{
    /* arrange */
    const char *links[] = { "/page", "/untyped", "/blocked" };
    /* act + assert */
    server(1, 0, 0, 0);
    for (int i = 0; i < 3; i++) {
        int id = add(links[i], 8);
        view_t v = wait_for(id, 0);
        check(!strcmp(v.state, "failed") && v.page, links[i]);
        check(!exists_in_dl("page") && !exists_in_dl("page.part") && !exists_in_dl("untyped.part"), "page: nothing on disk");
        dl_remove(id);
    }
    int ok = add("/script", 4);
    view_t v = wait_for(ok, 0);
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), "page: a file sent as HTML by a script still downloads");
    dl_remove(ok);
    remove_file("game.bin");
    /* a paused download given a page's link by mistake, then the right one */
    char url[128], err[192];
    server(1, 0, 0, 4000);
    int id = add("/files/game.bin", 4);
    wait_for(id, FILE_SIZE / 3);
    dl_pause(id);
    wait_state(id, "paused");
    long long had = view(id).done;
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/page", g_port);
    dl_set_url(id, url, NULL, 1, err, sizeof(err));
    v = wait_for(id, 0);
    check(!strcmp(v.state, "failed") && v.page && v.done == had && exists_in_dl("game.bin.part"), "page: what was downloaded is kept");
    server(1, 0, 0, 0);
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/files/game.bin", g_port);
    dl_set_url(id, url, NULL, 1, err, sizeof(err));
    v = wait_for(id, 0);
    check(!strcmp(v.state, "done") && !v.page && file_matches("game.bin", 0) && S.sent < FILE_SIZE - had / 2, "page: the right link goes on from there");
    dl_remove(id);
    remove_file("game.bin");
}

/* 0.16.33: nothing opens the page any more (OrbisWeb removed), but a page link given while another download
 * runs is still looked at at once: it fails right away (TorBox can take it) and the other one goes on */
static void test_dl_page_link_just_given_fails_at_once(void)
{
    /* arrange: one download runs, slowly */
    server(1, 0, 0, 4000);
    int busy = add("/files/game.bin", 4);
    wait_for(busy, FILE_SIZE / 10);
    /* act */
    int id = add("/page", 4);
    view_t v = wait_for(id, 0);
    /* assert */
    check(!strcmp(v.state, "failed") && v.page, "page: a page link fails at once though another download runs");
    check(!strcmp(view(busy).state, "running"), "page: which goes on");
    dl_remove(busy);
    for (int i = 0; i < 200 && exists_in_dl("game.bin.part"); i++) sleep_ms(50);
    dl_remove(id);
}

/* 0.16.41: a card that failed with nothing downloaded gives its name to the same file added again (TorBox's
 * part1 came as "...part1 (1).rar" next to a dead card and the 3-part RAR could not be extracted) */
static void test_dl_dead_failed_card_gives_its_name_to_a_new_download(void)
{
    /* arrange: a download named game.part1.rar that fails at once (403), with nothing on disk */
    char url[128], err[192];
    server(1, 0, 0, 0);
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/blocked", g_port);
    int dead = dl_add(url, g_dl_dir, "game.part1.rar", 4, 0, NULL, err, sizeof(err));
    view_t v = wait_for(dead, 0);
    check(!strcmp(v.state, "failed") && v.done == 0 && !strcmp(v.name, "game.part1.rar"), "name: the dead card had the name");
    /* act: the same file added again, with the same name */
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/files/game.bin", g_port);
    int id = dl_add(url, g_dl_dir, "game.part1.rar", 4, 0, NULL, err, sizeof(err));
    view_t w = wait_for(id, 0);
    /* assert */
    check(!strcmp(w.state, "done") && !strcmp(w.name, "game.part1.rar"), "name: the new download takes it (no \" (1)\")");
    check(exists_in_dl("game.part1.rar") && !exists_in_dl("game.part1 (1).rar"), "name: the file on disk has the right name");
    check(!strcmp(view(dead).name, "game.part1 (1).rar"), "name: the dead card is the one renamed");
    dl_remove(dead);
    dl_remove(id);
    char path[600];
    snprintf(path, sizeof(path), "%s/game.part1.rar", g_dl_dir);
    unlink(path);
}

static int queue_has(const char *text)
{
    char path[400], *buf = calloc(1, 200000);
    snprintf(path, sizeof(path), "%s/queue.json", g_state);
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(buf, 1, 199999, f) : 0;
    if (f) fclose(f);
    int found = n > 0 && strstr(buf, text) != NULL;
    free(buf);
    return found;
}

static void test_dl_speed_limit_holds_and_comes_off(void)
{
    /* arrange: 12 MB at 4 MB/s takes 3 s */
    server(1, 0, 0, 0);
    settings_set_limit(4 * 1024 * 1024);
    /* act */
    long long t = now_ms();
    int id = add("/files/game.bin", 8);
    view_t v = wait_for(id, 0);
    t = now_ms() - t;
    /* assert */
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0) && t > 2300 && t < 6000, "limit: the speed is held");
    dl_remove(id);
    remove_file("game.bin");
    settings_set_limit(100 * 1024);
    t = now_ms();
    id = add("/files/game.bin", 8);
    sleep_ms(1500);
    check(dl_is_active() && view(id).done < FILE_SIZE / 2, "limit: a low one is held");
    settings_set_limit(0);
    v = wait_for(id, 0);
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0) && now_ms() - t < 8000, "limit: taken off while running");
    check(!dl_is_active(), "nothing active at the end");
    dl_remove(id);
    remove_file("game.bin");
}

static void test_dl_headers_go_to_own_host_only(void)
{
    /* arrange */
    static http_opts_t o;
    char url[128], err[192];
    snprintf(o.cookie, sizeof(o.cookie), "s=1; t=2");
    snprintf(o.auth, sizeof(o.auth), "Bearer abc");
    snprintf(o.referer, sizeof(o.referer), "http://127.0.0.1/page?x=1");
    snprintf(o.agent, sizeof(o.agent), "Test/1");
    server(1, 0, 0, 4000);
    /* act: a restart in the middle keeps them */
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/needs.bin", g_port);
    int id = dl_add(url, g_dl_dir, "", 4, 0, &o, err, sizeof(err));
    wait_for(id, FILE_SIZE / 3);
    dl_pause(id);
    wait_state(id, "paused");
    dl_stop();
    int saved = queue_has("s=1; t=2");
    dl_init(g_state);
    server(1, 0, 0, 0);
    dl_resume(id);
    view_t v = wait_for(id, 0);
    /* assert */
    check(saved && !strcmp(v.state, "done") && file_matches("game.bin", 0), "headers: sent, also after a restart");
    jb_t b;
    jb_init(&b);
    dl_state_json(&b);
    check(!strstr(b.buf, "Bearer") && !strstr(b.buf, "s=1"), "headers: not in the state");
    jb_free(&b);
    dl_stop();
    check(!queue_has("Bearer") && !queue_has("s=1"), "headers: forgotten when the file is complete");
    dl_init(g_state);
    dl_remove(id);
    remove_file("game.bin");
    /* a redirect to another host */
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/away", g_port);
    id = dl_add(url, g_dl_dir, "", 4, 0, &o, err, sizeof(err));
    v = wait_for(id, 0);
    check(!strcmp(v.state, "done") && S.leaked == 0 && S.right >= 5, "headers: another host gets no cookie, no login, only the referring site");
    dl_remove(id);
    remove_file("game.bin");
    /* a new link on another host drops them */
    server(1, 0, 0, 4000);
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/needs.bin", g_port);
    id = dl_add(url, g_dl_dir, "", 4, 0, &o, err, sizeof(err));
    wait_for(id, 1024 * 1024);
    dl_pause(id);
    wait_state(id, "paused");
    server(1, 0, 0, 0);
    snprintf(url, sizeof(url), "http://localhost:%d/needs.bin", g_port);
    dl_set_url(id, url, NULL, 1, err, sizeof(err));
    v = wait_for(id, 0);
    check(!strcmp(v.state, "failed"), "headers: a new link on another host does not get them");
    dl_remove(id);
    snprintf(o.cookie, sizeof(o.cookie), "a=1\r\nHost: evil");
    check(!dl_add(url, g_dl_dir, "", 4, 0, &o, err, sizeof(err)), "headers: more than one line is refused");
}

static void test_dl_clear_finished(void)
{
    /* arrange: one download that finishes, one that fails (a page link), and one left running --
     * dl_clear_finished() must remove only the first two and leave the third (and its file) alone.
     * Added after real hardware (08/12) showed done/failed entries had no per-item way to leave the
     * fixed-size list at all once filtered out of the page's own download view, silently filling it
     * up over many test runs and blocking every new download with no visible error. */
    dl_clear_finished(); /* earlier tests above leave their own done/failed entries behind; start clean */

    server(1, 0, 0, 0);
    int done_id = add("/files/game.bin", 8);
    wait_for(done_id, 0);
    check(!strcmp(view(done_id).state, "done"), "clear_finished: setup, one finished");
    remove_file("game.bin");

    int failed_id = add("/page", 8);
    wait_for(failed_id, 0);
    check(!strcmp(view(failed_id).state, "failed"), "clear_finished: setup, one failed");

    server(1, 0, 0, 4000);
    int running_id = add("/files/game.bin", 1);
    sleep_ms(50); /* give it a moment to leave "queued" before clearing */

    /* act */
    int n = dl_clear_finished();

    /* assert */
    check(n == 2, "clear_finished: reports exactly the done and the failed entry removed");
    check(!view(done_id).found, "clear_finished: the done entry is gone from the list");
    check(!view(failed_id).found, "clear_finished: the failed entry is gone from the list");
    check(view(running_id).found, "clear_finished: a still-active download is left alone");

    dl_remove(running_id);
    remove_file("game.bin");
    server(1, 0, 0, 0);
}

static void test_dl_add_outside_roots_refused(void)
{
    /* arrange */
    char err[192];
    /* act */
    int id = dl_add("http://127.0.0.1/x", "/etc", "", 8, 0, NULL, err, sizeof(err));
    int bad = dl_add("ftp://x/y", g_dl_dir, "", 8, 0, NULL, err, sizeof(err));
    /* assert */
    check(!id && !bad, "folder outside the roots and non-http links refused");
}

static void write_state(const char *name, const char *text, size_t n)
{
    char path[400];
    snprintf(path, sizeof(path), "%s/%s", g_state, name);
    FILE *f = fopen(path, "wb");
    if (n) fwrite(text, 1, n, f);
    fclose(f);
}

/* 0.16.59: a console that lost power came back with an empty queue.json, and the list with it (tester, 23/12) */
static void test_dl_damaged_list_comes_back_from_its_copy(void)
{
    static const char zeros[500];
    static const char *const how[] = { "empty", "zeros", "cut in the middle", "missing" };
    for (int k = 0; k < 4; k++) {
        char what[120], path[400];
        server(1, 0, 0, 4000);
        int id = add("/files/game.bin", 4);
        wait_for(id, FILE_SIZE / 3);
        dl_pause(id);
        wait_state(id, "paused");
        dl_stop();
        if (k == 0) write_state("queue.json", "", 0);
        if (k == 1) write_state("queue.json", zeros, sizeof(zeros));
        if (k == 2) write_state("queue.json", "{\"next_id\":9,\"downloads\":[{\"id\":1,\"url\":\"http://127.0", 54);
        snprintf(path, sizeof(path), "%s/queue.json", g_state);
        if (k == 3) unlink(path);
        dl_init(g_state);
        view_t v = view(id);
        snprintf(what, sizeof(what), "damaged list (%s): the download is back, with its progress", how[k]);
        check(v.found && !strcmp(v.state, "paused") && v.done >= FILE_SIZE / 3, what);
        server(1, 0, 0, 0);
        dl_resume(id);
        v = wait_for(id, 0);
        snprintf(what, sizeof(what), "damaged list (%s): it goes on and the bytes match", how[k]);
        check(!strcmp(v.state, "done") && file_matches("game.bin", 0) && S.sent < FILE_SIZE - FILE_SIZE / 6, what);
        dl_remove(id);
        remove_file("game.bin");
    }
    /* a good but empty list is not undone by an older copy */
    dl_stop();
    write_state("queue.bak.json", "{\"next_id\":9,\"downloads\":[{\"id\":7,\"url\":\"http://127.0.0.1/x\",\"dir\":\"/x\",\"state\":\"paused\"}]}\n", 88);
    write_state("queue.json", "{\"next_id\":50,\"downloads\":[]}\n", 30);
    dl_init(g_state);
    check(!view(7).found, "good empty list: the copy is not used");
    /* both damaged: an empty list, no crash */
    dl_stop();
    write_state("queue.json", zeros, 100);
    write_state("queue.bak.json", zeros, 100);
    dl_init(g_state);
    check(!view(7).found, "list and copy damaged: starts empty");
}

/* Leaves game.bin.part on the disk with no download in the list */
static void orphan_part(void)
{
    server(1, 0, 0, 4000);
    int id = add("/files/game.bin", 4);
    wait_for(id, FILE_SIZE / 3);
    dl_pause(id);
    wait_state(id, "paused");
    dl_stop();
    write_state("queue.json", "", 0);
    write_state("queue.bak.json", "", 0);
    dl_init(g_state);
}

static void test_dl_same_link_again_goes_on_with_the_part_on_disk(void)
{
    char url[128], err[192];
    for (int named = 0; named < 2; named++) { /* without a name, and with the one the extension sends */
        orphan_part();
        server(1, 0, 0, 0);
        snprintf(url, sizeof(url), "http://127.0.0.1:%d/files/game.bin", g_port);
        int id = named ? dl_add(url, g_dl_dir, "game.bin", 4, 0, NULL, err, sizeof(err)) : add("/files/game.bin", 4);
        view_t v = wait_for(id, 0);
        check(!strcmp(v.state, "done") && !strcmp(v.name, "game.bin") && file_matches("game.bin", 0),
              named ? "part on disk (named): same name, bytes match" : "part on disk: same name, bytes match");
        check(S.sent < FILE_SIZE - FILE_SIZE / 6, "part on disk: what was done is not downloaded again");
        check(!exists_in_dl("game.bin.part") && !exists_in_dl("game (1).bin"), "part on disk: nothing left over");
        dl_remove(id);
        remove_file("game.bin");
    }
    /* another file with the same name and size: its ETag says so, and the old part is not touched */
    orphan_part();
    S.seed = 5;
    server(1, 0, 0, 0);
    int id = add("/files/game.bin", 4);
    view_t v = wait_for(id, 0);
    check(!strcmp(v.state, "done") && !strcmp(v.name, "game (1).bin") && file_matches("game (1).bin", 5),
          "another file (ETag): its own name, from the start");
    check(exists_in_dl("game.bin.part") && exists_in_dl("game.bin.part.json"), "another file (ETag): the old part stays");
    dl_remove(id);
    remove_file("game (1).bin");
    remove_file("game.bin.part");
    remove_file("game.bin.part.json");
    S.seed = 0;
    /* the part of a download still in the list is never taken */
    server(1, 0, 0, 4000);
    int a = add("/files/game.bin", 4);
    wait_for(a, FILE_SIZE / 3);
    dl_pause(a);
    wait_state(a, "paused");
    server(1, 0, 0, 0);
    int b = add("/files/game.bin", 4);
    v = wait_for(b, 0);
    check(!strcmp(v.state, "done") && !strcmp(v.name, "game (1).bin") && file_matches("game (1).bin", 0) && !strcmp(view(a).state, "paused"),
          "a part still in the list is not taken");
    dl_resume(a);
    v = wait_for(a, 0);
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), "and its own download still goes on");
    dl_remove(a);
    dl_remove(b);
    remove_file("game.bin");
    remove_file("game (1).bin");
}

/* 0.0.137 (Kelvin): 64 really opens 64; 32 stays 32; with two together each has its half */
static void test_dl_64_connections_are_real(void)
{
    static const int ask[] = { 64, 32 };
    char what[100];
    g_size = 100LL * 1024 * 1024 + 5;
    for (int i = 0; i < 2; i++) {
        server(1, 0, 0, 1500);
        int id = add("/files/game.bin", ask[i]);
        view_t v = wait_for(id, 0);
        snprintf(what, sizeof(what), "%d asked: %d open at once, bytes match", ask[i], v.accepted);
        check(!strcmp(v.state, "done") && v.accepted == ask[i] && file_matches("game.bin", 0), what);
        dl_remove(id);
        remove_file("game.bin");
    }
    settings_apply("{\"parallel\":2}");
    server(1, 0, 0, 12000);
    S.peak = 0;
    int a = add("/files/game.bin", 64);
    wait_for(a, 1024 * 1024);
    int b = add("/files/game.bin", 64);
    wait_for(b, 1024 * 1024);
    view_t vb = wait_for(b, 0), va = wait_for(a, 0);
    printf("two with 64: %d + %d, peak %d\n", va.accepted, vb.accepted, S.peak);
    check(!strcmp(va.state, "done") && !strcmp(vb.state, "done"), "two with 64: both done");
    check(S.peak > 64 && vb.accepted == 32, "two with 64: the second one gets half");
    settings_apply("{\"parallel\":1}");
    dl_remove(a);
    dl_remove(b);
    remove_file("game.bin");
    remove_file("game (1).bin");
    g_size = FILE_SIZE;
}

/* 0.0.136 (Kelvin, 30/12): a 10.6 GB part on a FAT32 drive stopped at 4 GB */
static void test_dl_fat32_refuses_a_big_file_before_starting(void)
{
    server(1, 0, 0, 0);
    setenv("PS4DM_TEST_FAT32", g_dl_dir, 1);
    int big = add("/huge", 4);
    view_t v = wait_for(big, 0);
    check(!strcmp(v.state, "failed") && strstr(v.error, "FAT32"), "fat32: the big file is refused, saying why");
    check(!exists_in_dl("huge.rar.part") && !exists_in_dl("huge.rar"), "fat32: nothing was written");
    dl_remove(big);
    int small = add("/files/game.bin", 4);
    v = wait_for(small, 0);
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), "fat32: a small file downloads as before");
    dl_remove(small);
    remove_file("game.bin");
    unsetenv("PS4DM_TEST_FAT32");
}

/* When the drive does not say it is FAT32, the write that passes the limit does (EFBIG, made here with a limit of 5 MB) */
static void test_dl_file_too_big_for_the_drive_says_fat32(void)
{
    struct rlimit was, lim;
    server(1, 0, 0, 0);
    signal(SIGXFSZ, SIG_IGN);
    getrlimit(RLIMIT_FSIZE, &was);
    lim = was;
    lim.rlim_cur = 5 * 1024 * 1024;
    setrlimit(RLIMIT_FSIZE, &lim);
    int id = add("/files/game.bin", 1);
    view_t v = wait_for(id, 0);
    setrlimit(RLIMIT_FSIZE, &was);
    check(!strcmp(v.state, "failed") && strstr(v.error, "FAT32"), "too big: the message says FAT32");
    dl_remove(id);
    remove_file("game.bin.part");
    remove_file("game.bin.part.json");
}

static void drive(int out)
{
    char a[700], b[700];
    static const char *const f[] = { "game.bin.part", "game.bin.part.json" };
    for (int i = 0; i < 2; i++) {
        snprintf(a, sizeof(a), "%s/%s", g_dl_dir, f[i]);
        snprintf(b, sizeof(b), "%s/%s", g_root, f[i]);
        check(rename(out ? a : b, out ? b : a) == 0, "drive: files moved");
    }
    if (out) setenv("PS4DM_TEST_NO_DRIVE", g_dl_dir, 1);
    else unsetenv("PS4DM_TEST_NO_DRIVE");
}

/* how: 0 the service goes on, 1 it starts again without the drive, 2 the file came back shorter than its notes say */
static void test_dl_drive_out_keeps_what_was_done(int how)
{
    char what[120], part[700];
    server(1, 0, 0, 1000);
    int id = add("/files/game.bin", 1);
    wait_for(id, FILE_SIZE * 2 / 3);
    dl_pause(id);
    wait_state(id, "paused");
    drive(1);
    if (how == 1) {
        dl_stop();
        dl_init(g_state);
    }
    for (int i = 0; i < 2; i++) { /* tried twice without it */
        dl_retry(id, -1, NULL);
        view_t v = wait_for(id, 0);
        snprintf(what, sizeof(what), "drive out (%d): says it is not connected, not that there is no space", how);
        check(!strcmp(v.state, "failed") && strstr(v.error, "not connected"), what);
    }
    drive(0);
    snprintf(part, sizeof(part), "%s/game.bin.part", g_dl_dir);
    if (how == 2) check(truncate(part, FILE_SIZE / 2) == 0, "drive: cut");
    server(1, 0, 0, 0);
    dl_retry(id, -1, NULL);
    view_t v = wait_for(id, 0);
    snprintf(what, sizeof(what), "drive back (%d): done and bytes match", how);
    check(!strcmp(v.state, "done") && file_matches("game.bin", 0), what);
    snprintf(what, sizeof(what), "drive back (%d): it went on, not from the beginning", how);
    check(S.sent < FILE_SIZE - 1024 * 1024, what);
    dl_remove(id);
    remove_file("game.bin");
}

/* PS4DM_TEST_PART="1/3" runs a third of the tests, so the parts can run side by side; without it, all */
static int mine(void)
{
    static int n;
    int k, of;
    const char *t = getenv("PS4DM_TEST_PART");
    return !t || sscanf(t, "%d/%d", &k, &of) != 2 || of < 1 || n++ % of == k - 1;
}

int main(void)
{
    char tmpl[] = "/tmp/ps5dm_dl_XXXXXX";
    if (!mkdtemp(tmpl)) return 1;
    snprintf(g_root, sizeof(g_root), "%s", tmpl);
    snprintf(g_state, sizeof(g_state), "%s/state", g_root);
    snprintf(g_dl_dir, sizeof(g_dl_dir), "%s/dl", g_root);
    mkdir(g_state, 0777);
    mkdir(g_dl_dir, 0777);
    char logp[400];
    snprintf(logp, sizeof(logp), "%s/log.txt", g_root);
    log_init(logp);
    const char *roots[] = { g_root };
    fs_set_roots(roots, 1);
    fs_set_changed(history_path_changed);
    history_init(g_state);
    settings_init(g_state);
    if (!start_server() || !http_init() || !dl_init(g_state)) {
        printf("test_dl_local: setup failed\n");
        return 1;
    }

    if (mine()) test_dl_ranges_eight_connections_file_matches();
    if (mine()) test_dl_no_ranges_one_connection_file_matches();
    if (mine()) test_dl_server_limits_connections_goes_on_with_accepted();
    if (mine()) test_dl_cut_connections_retry_file_matches();
    if (mine()) test_dl_redirect_followed_file_matches();
    if (mine()) test_dl_reuses_the_link_box_file_link();
    if (mine()) test_dl_pause_restart_resume_keeps_what_was_done();
    if (mine()) test_dl_pending_name_reads_a_renamed_pkg_head();
    if (mine()) test_dl_file_changed_on_server_starts_over();
    if (mine()) test_dl_paused_part_holds_the_extraction_but_not_the_files();
    if (mine()) test_dl_cancel_deletes_temporary_files();
    if (mine()) test_history_move_delete_cancel_follow_the_file();
    if (mine()) test_dl_page_link_refused_keeps_part();
    if (mine()) test_dl_page_link_just_given_fails_at_once();
    if (mine()) test_dl_dead_failed_card_gives_its_name_to_a_new_download();
    if (mine()) test_dl_speed_limit_holds_and_comes_off();
    if (mine()) test_dl_headers_go_to_own_host_only();
    if (mine()) test_dl_add_outside_roots_refused();
    if (mine()) test_dl_clear_finished();
    if (mine()) test_dl_64_connections_are_real();
    if (mine()) test_dl_fat32_refuses_a_big_file_before_starting();
    if (mine()) test_dl_file_too_big_for_the_drive_says_fat32();
    for (int how = 0; how < 3; how++) if (mine()) test_dl_drive_out_keeps_what_was_done(how);
    if (mine()) test_dl_damaged_list_comes_back_from_its_copy();
    if (mine()) test_dl_same_link_again_goes_on_with_the_part_on_disk();
    dl_stop();

    char cmd[400];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", g_root);
    if (system(cmd) != 0) printf("cleanup failed\n");
    printf("test_dl_local: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0;
}
