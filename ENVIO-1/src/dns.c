/* A small DNS client (type A, over UDP). Used where getaddrinfo cannot find a name server. */
#include "dns.h"

#include <arpa/inet.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define CACHE_N   16
#define CACHE_SEC 60

typedef struct {
    char host[256];
    struct in_addr addr;
    time_t when;
} cache_t;

static cache_t g_cache[CACHE_N];
static pthread_mutex_t g_cache_mutex = PTHREAD_MUTEX_INITIALIZER;

static int cache_get(const char *host, struct in_addr *out)
{
    int ok = 0;
    time_t now = time(NULL);
    pthread_mutex_lock(&g_cache_mutex);
    for (int i = 0; i < CACHE_N; i++)
        if (g_cache[i].host[0] && now - g_cache[i].when < CACHE_SEC && strcasecmp(g_cache[i].host, host) == 0) {
            *out = g_cache[i].addr;
            ok = 1;
            break;
        }
    pthread_mutex_unlock(&g_cache_mutex);
    return ok;
}

static void cache_put(const char *host, struct in_addr addr)
{
    static int next;
    pthread_mutex_lock(&g_cache_mutex);
    cache_t *c = &g_cache[next++ % CACHE_N];
    snprintf(c->host, sizeof(c->host), "%s", host);
    c->addr = addr;
    c->when = time(NULL);
    pthread_mutex_unlock(&g_cache_mutex);
}

/* the question: labels of the name, then type A, class IN */
static int build_query(unsigned short id, const char *host, unsigned char *q, size_t cap)
{
    size_t n = 0;
    if (cap < 18 + strlen(host)) return 0;
    q[n++] = (unsigned char)(id >> 8);
    q[n++] = (unsigned char)id;
    q[n++] = 0x01; /* recursion desired */
    q[n++] = 0x00;
    q[n++] = 0; q[n++] = 1; /* one question */
    for (int i = 0; i < 6; i++) q[n++] = 0;
    const char *p = host;
    while (*p) {
        const char *dot = strchr(p, '.');
        size_t len = dot ? (size_t)(dot - p) : strlen(p);
        if (len == 0 || len > 63) return 0;
        q[n++] = (unsigned char)len;
        memcpy(q + n, p, len);
        n += len;
        p += len;
        if (*p == '.') p++;
    }
    q[n++] = 0;
    q[n++] = 0; q[n++] = 1; /* A */
    q[n++] = 0; q[n++] = 1; /* IN */
    return (int)n;
}

/* a name in the answer: labels or a compression pointer; returns the offset after it */
static int skip_name(const unsigned char *r, int len, int off)
{
    while (off < len) {
        unsigned char c = r[off];
        if (c == 0) return off + 1;
        if ((c & 0xC0) == 0xC0) return off + 2 <= len ? off + 2 : -1;
        off += 1 + c;
    }
    return -1;
}

/* the first A record of the answer, or 0 */
static int parse_answer(const unsigned char *r, int len, unsigned short id, struct in_addr *out)
{
    if (len < 12 || (unsigned)((r[0] << 8) | r[1]) != id) return 0;
    if (!(r[2] & 0x80) || (r[3] & 0x0F) != 0) return 0; /* a response, no error */
    int qd = (r[4] << 8) | r[5], an = (r[6] << 8) | r[7];
    int off = 12;
    for (int i = 0; i < qd; i++) {
        off = skip_name(r, len, off);
        if (off < 0 || off + 4 > len) return 0;
        off += 4;
    }
    for (int i = 0; i < an; i++) {
        off = skip_name(r, len, off);
        if (off < 0 || off + 10 > len) return 0;
        int type = (r[off] << 8) | r[off + 1];
        int cls = (r[off + 2] << 8) | r[off + 3];
        int rdlen = (r[off + 8] << 8) | r[off + 9];
        off += 10;
        if (off + rdlen > len) return 0;
        if (type == 1 && cls == 1 && rdlen == 4) {
            memcpy(&out->s_addr, r + off, 4);
            return 1;
        }
        off += rdlen;
    }
    return 0;
}

static int ask(const struct sockaddr_in *srv, const char *host, struct in_addr *out)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return 0;
    struct timeval tv = { 3, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    static unsigned short counter;
    unsigned short id = (unsigned short)(((unsigned)time(NULL) * 31u) ^ (++counter * 7919u) ^ (unsigned)getpid());
    unsigned char q[300], r[1500];
    int ql = build_query(id, host, q, sizeof(q)), ok = 0;
    if (ql > 0) {
        for (int attempt = 0; attempt < 2 && !ok; attempt++) {
            if (sendto(fd, q, (size_t)ql, 0, (const struct sockaddr *)srv, sizeof(*srv)) != ql) continue;
            ssize_t n = recvfrom(fd, r, sizeof(r), 0, NULL, NULL);
            if (n > 0) ok = parse_answer(r, (int)n, id, out);
            if (n > 0 && !ok) break; /* it answered: no such name, no point in asking again */
        }
    }
    close(fd);
    return ok;
}

static int next_server(const char **list, struct sockaddr_in *srv)
{
    const char *p = *list;
    while (*p == ',' || *p == ' ') p++;
    if (!*p) return 0;
    char item[64];
    size_t n = strcspn(p, ", ");
    snprintf(item, sizeof(item), "%.*s", (int)n, p);
    *list = p + n;
    int port = 53;
    char *colon = strchr(item, ':');
    if (colon) {
        port = atoi(colon + 1);
        *colon = 0;
    }
    memset(srv, 0, sizeof(*srv));
    srv->sin_family = AF_INET;
    srv->sin_port = htons((unsigned short)port);
    return inet_pton(AF_INET, item, &srv->sin_addr) == 1 ? 1 : -1;
}

int dns_resolve(const char *host, struct in_addr *out)
{
    if (!host || !*host) return 0;
    if (inet_pton(AF_INET, host, out) == 1) return 1;
    if (cache_get(host, out)) return 1;
    const char *env = getenv("PS4DM_DNS");
    const char *list = env && *env ? env : "8.8.8.8,1.1.1.1,9.9.9.9";
    struct sockaddr_in srv;
    int r;
    while ((r = next_server(&list, &srv)) != 0) {
        if (r < 0) continue;
        if (ask(&srv, host, out)) {
            cache_put(host, *out);
            return 1;
        }
    }
    return 0;
}
