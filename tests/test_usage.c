/* The active users count: what is sent, what is kept, and that "off" sends nothing. A tiny server stands in for ours. */
#include "../src/usage.h"
#include "../src/http.h"
#include "../src/util.h"
#include <arpa/inet.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int n_ok, n_bad, g_hits, g_srv;
static char g_got[2048];
static const char *g_answer = "HTTP/1.1 200 OK\r\nContent-Length: 30\r\nConnection: close\r\n\r\n{\"ok\":true,\"day\":\"2026-12-31\"}\n";
static void ok(const char *what, int v) { if (v) n_ok++; else { n_bad++; printf("FAIL: %s\n", what); } }
static void *server(void *a)
{
    (void)a;
    for (;;) {
        int c = accept(g_srv, NULL, NULL);
        if (c < 0) return NULL;
        size_t len = 0;
        ssize_t r;
        memset(g_got, 0, sizeof(g_got));
        while (len < sizeof(g_got) - 1 && (r = read(c, g_got + len, sizeof(g_got) - 1 - len)) > 0) {
            len += (size_t)r;
            char *e = strstr(g_got, "\r\n\r\n");
            if (e && strchr(e, '}')) break;
        }
        g_hits++;
        if (write(c, g_answer, strlen(g_answer)) < 0) perror("write");
        close(c);
    }
}
static int file_has(const char *path, const char *s)
{
    char b[256] = "";
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    b[fread(b, 1, sizeof(b) - 1, f)] = 0;
    fclose(f);
    return strstr(b, s) != NULL;
}
int main(void)
{
    char dir[] = "/tmp/usageXXXXXX", file[64], url[64], b[128];
    if (!mkdtemp(dir)) return 1;
    snprintf(file, sizeof(file), "%s/usage.json", dir);
    http_init();
    usage_init(dir);
    ok("a PC build counts nothing", !usage_available() && !usage_send());
    struct sockaddr_in sa = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    socklen_t sl = sizeof(sa);
    g_srv = socket(AF_INET, SOCK_STREAM, 0);
    if (bind(g_srv, (void *)&sa, sl) || listen(g_srv, 4) || getsockname(g_srv, (void *)&sa, &sl)) return 1;
    pthread_t th;
    pthread_create(&th, NULL, server, NULL);
    snprintf(url, sizeof(url), "http://127.0.0.1:%d/p", ntohs(sa.sin_port));
    setenv("PS4DM_COUNT_URL", url, 1);
    ok("on by default", usage_on());
    usage_firmware("13.04");
    usage_body(b, sizeof(b));
    ok("the first time: no day", strstr(b, "\"fw\":\"13.04\",\"last\":\"\"}") != NULL);
    ok("counted", usage_send() && g_hits == 1);
    ok("the server's day is kept", file_has(file, "\"last\":\"2026-12-31\""));
    ok("sent again: with the day", usage_send() && strstr(g_got, "\"last\":\"2026-12-31\"}") != NULL);
    char *body = strstr(g_got, "\r\n\r\n");
    ok("nothing else is in the body", body && strstr(body, "{\"v\":\"") == body + 4 && strlen(body + 4) < 70);
    ok("off is saved", usage_set(0) && !usage_on() && file_has(file, "\"on\":false"));
    int before = g_hits;
    ok("off sends nothing", !usage_send() && g_hits == before);
    usage_init(dir);
    ok("off after a restart", !usage_on() && !usage_send() && g_hits == before);
    ok("on again keeps the day", usage_set(1) && file_has(file, "\"on\":true,\"last\":\"2026-12-31\""));
    g_answer = "HTTP/1.1 503 No\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
    ok("a server error is not a count", !usage_send() && file_has(file, "2026-12-31"));
    g_answer = "HTTP/1.1 200 OK\r\nContent-Length: 28\r\nConnection: close\r\n\r\n{\"day\":\"2026\\\",\\\"x\\\":\\\"y-1\"}";
    ok("a day that is not a day is refused", !usage_send() && file_has(file, "2026-12-31"));
    FILE *f = fopen(file, "wb");
    if (f) { fputs("garbage", f); fclose(f); }
    usage_init(dir);
    ok("a broken file: on, no day", usage_on() && usage_body(b, sizeof(b)) > 0 && strstr(b, "\"last\":\"\"") != NULL);
    usage_stop();
    unlink(file);
    rmdir(dir);
    printf("test_usage: %d ok, %d failed\n", n_ok, n_bad);
    return n_bad != 0;
}
