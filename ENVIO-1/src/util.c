#include "util.h"
#include "log.h"

#include <arpa/inet.h>
#include <sys/types.h> /* u_int etc. -- some PS4 toolchains' <ifaddrs.h> uses these without including it itself */
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <fcntl.h>
#include <unistd.h>

#ifdef PS4DM_APP
/* 0.16.34: OpenOrbis's time.h has Linux's numbers (CLOCK_MONOTONIC = 1), but the PS4 kernel is FreeBSD's,
 * where 1 is CLOCK_VIRTUAL -- the app's own CPU time, which only moves while the app works. So in the app every
 * "every N seconds" ran many times too slow: the TV's "Up for" stuck at minutes after an hour, "screen: working"
 * 1-19 min late, the TV redrawn rarely (16/12). FreeBSD's CLOCK_MONOTONIC is 4; libkernel takes FreeBSD's
 * numbers. (The daemon's SDK already gets it right: its download times match the wall clock.) */
int sceKernelClockGettime(int clock_id, struct timespec *tp);
#define PS4_CLOCK_MONOTONIC 4
#endif

long long now_ms(void)
{
    struct timespec ts;
#ifdef PS4DM_APP
    if (sceKernelClockGettime(PS4_CLOCK_MONOTONIC, &ts) != 0) clock_gettime(CLOCK_REALTIME, &ts);
#else
    clock_gettime(CLOCK_MONOTONIC, &ts);
#endif
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void sleep_ms(int ms)
{
    if (ms > 0) usleep((useconds_t)ms * 1000);
}

/* The address the system would use to reach the internet: a UDP socket "connected" to a public address
 * sends nothing, but the system picks the interface, and getsockname says which address it has. The console's
 * getifaddrs gives nothing, so this is the way there. */
static int ipv4_by_route(char *out, size_t n)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return 0;
    struct sockaddr_in to, me;
    socklen_t ml = sizeof(me);
    int ok = 0;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(53);
    inet_pton(AF_INET, "8.8.8.8", &to.sin_addr);
    if (connect(fd, (struct sockaddr *)&to, sizeof(to)) == 0 && getsockname(fd, (struct sockaddr *)&me, &ml) == 0 &&
        me.sin_addr.s_addr != 0 && (ntohl(me.sin_addr.s_addr) >> 24) != 127)
        ok = inet_ntop(AF_INET, &me.sin_addr, out, (socklen_t)n) != NULL;
    close(fd);
    return ok;
}

int local_ipv4(char *out, size_t n)
{
    struct ifaddrs *list, *ifa;
    int found = 0;
    if (getifaddrs(&list) == 0) {
        for (ifa = list; ifa && !found; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            if (!(ifa->ifa_flags & IFF_UP) || (ifa->ifa_flags & IFF_LOOPBACK)) continue;
            found = inet_ntop(AF_INET, &((struct sockaddr_in *)ifa->ifa_addr)->sin_addr, out, (socklen_t)n) != NULL;
        }
        freeifaddrs(list);
    }
    return found || ipv4_by_route(out, n);
}

#define THREAD_STACK (512 * 1024)

typedef struct {
    void *(*fn)(void *);
    void *arg;
    const char *name;
} thread_boot_t;

static void *thread_boot(void *p)
{
    thread_boot_t b = *(thread_boot_t *)p;
    free(p);
    log_thread_name(b.name);
    return b.fn(b.arg);
}

int thread_start(pthread_t *t, void *(*fn)(void *), void *arg, const char *name)
{
    thread_boot_t *b = malloc(sizeof(*b));
    if (!b) return 0;
    b->fn = fn;
    b->arg = arg;
    b->name = name;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, THREAD_STACK);
    int err = pthread_create(t, &attr, thread_boot, b);
    pthread_attr_destroy(&attr);
    if (err != 0) {
        free(b);
        log_line("thread: %s not started (error %d)", name, err);
        return 0;
    }
    return 1;
}

long long file_size_of(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    off_t e = lseek(fd, 0, SEEK_END);
    close(fd);
    return e < 0 ? -1 : (long long)e;
}

unsigned long long buf_sig(const void *buf, size_t len)
{
    unsigned long long h = 1469598103934665603ULL;
    const unsigned char *p = (const unsigned char *)buf;
    for (size_t i = 0; i < len; i++) h = (h ^ p[i]) * 1099511628211ULL;
    h ^= (unsigned long long)len * 0x9E3779B97F4A7C15ULL;
    return h ? h : 1;
}

unsigned long long file_sig(const char *path, size_t max)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    unsigned long long h = 1469598103934665603ULL;
    size_t len = 0;
    unsigned char chunk[4096];
    ssize_t n;
    while (len < max && (n = read(fd, chunk, sizeof(chunk))) > 0) {
        for (ssize_t i = 0; i < n; i++) h = (h ^ chunk[i]) * 1099511628211ULL;
        len += (size_t)n;
    }
    close(fd);
    h ^= (unsigned long long)len * 0x9E3779B97F4A7C15ULL;
    return h ? h : 1;
}

void ratewin_add(ratewin_t *w, long long now, long long value, long long window_ms)
{
    if (w->n && now - w->t[w->n - 1] < 1000) return;
    int drop = 0; /* what left the window goes, but one sample from its start stays */
    while (drop + 1 < w->n && now - w->t[drop + 1] >= window_ms) drop++;
    if (!drop && w->n == RATEWIN_MAX) drop = 1;
    for (int i = drop; drop && i < w->n; i++) w->t[i - drop] = w->t[i], w->v[i - drop] = w->v[i];
    w->n -= drop;
    w->t[w->n] = now;
    w->v[w->n] = value;
    w->n++;
}

double ratewin_rate(const ratewin_t *w, long long now, long long value)
{
    if (!w->n || now - w->t[0] < 3000) return -1;
    return (double)(value - w->v[0]) * 1000.0 / (double)(now - w->t[0]);
}
