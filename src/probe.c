#include "probe.h"

#include "log.h"
#include "util.h"
#include "version.h"

#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define PROBE_PORT 8131

static char g_log_path[300];
static time_t g_started;
static pthread_t g_thread;

void probe_set_log(const char *path)
{
    snprintf(g_log_path, sizeof(g_log_path), "%s", path);
}

static void check_path(char *out, size_t n, size_t *len, const char *path)
{
    struct stat st;
    int r = stat(path, &st);
    *len += (size_t)snprintf(out + *len, n - *len, "%s: %s", path, r == 0 ? (S_ISDIR(st.st_mode) ? "folder" : "file") : "missing");
    if (r != 0) *len += (size_t)snprintf(out + *len, n - *len, " (%s)", strerror(errno));
    *len += (size_t)snprintf(out + *len, n - *len, "\n");
}

static void answer(int c)
{
    static char text[9000];
    size_t len = 0;
    len += (size_t)snprintf(text + len, sizeof(text) - len, "%s %s (build %d) probe\nstep: %s\nrunning for: %ld s\n\n", PSDM_NAME,
                            PSDM_VERSION, PSDM_BUILD, log_current_step(), (long)(time(NULL) - g_started));
    check_path(text, sizeof(text), &len, "/data");
    check_path(text, sizeof(text), &len, "/data/ps4dm");
    check_path(text, sizeof(text), &len, "/mnt/usb0");
    check_path(text, sizeof(text), &len, "/mnt/usb1");
    FILE *w = fopen("/data/ps4dm/.probe", "w");
    len += (size_t)snprintf(text + len, sizeof(text) - len, "write in /data/ps4dm: %s", w ? "ok" : strerror(errno));
    if (w) {
        fputs("x", w);
        fclose(w);
        unlink("/data/ps4dm/.probe");
    }
    len += (size_t)snprintf(text + len, sizeof(text) - len, "\nlog file: %s\n\n--- end of the log ---\n", g_log_path[0] ? g_log_path : "(not set yet)");
    FILE *f = g_log_path[0] ? fopen(g_log_path, "r") : NULL;
    if (f) {
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        long from = size > 5000 ? size - 5000 : 0;
        fseek(f, from, SEEK_SET);
        size_t got = fread(text + len, 1, sizeof(text) - len - 1, f);
        len += got;
        fclose(f);
    } else {
        len += (size_t)snprintf(text + len, sizeof(text) - len, "(no log to read: %s)\n", g_log_path[0] ? strerror(errno) : "no path");
    }
    char head[160];
    int hn = snprintf(head, sizeof(head), "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: %zu\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n", len);
    if (write(c, head, (size_t)hn) < 0) return;
    size_t off = 0;
    while (off < len) {
        ssize_t w2 = write(c, text + off, len - off);
        if (w2 <= 0) break;
        off += (size_t)w2;
    }
}

static void *probe_server(void *arg)
{
    (void)arg;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return NULL;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    struct sockaddr_in sin;
    memset(&sin, 0, sizeof(sin));
    sin.sin_family = AF_INET;
    sin.sin_port = htons(PROBE_PORT);
    sin.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&sin, sizeof(sin)) != 0 || listen(fd, 4) != 0) {
        close(fd);
        return NULL;
    }
    for (;;) {
        int c = accept(fd, NULL, NULL);
        if (c < 0) {
            if (errno == EINTR) continue;
            sleep_ms(200);
            continue;
        }
        char req[512];
        struct timeval tv = { 2, 0 };
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        if (read(c, req, sizeof(req)) >= 0) answer(c);
        close(c);
    }
    return NULL;
}

void probe_start(void)
{
    g_started = time(NULL);
    thread_start(&g_thread, probe_server, NULL, "probe");
}
