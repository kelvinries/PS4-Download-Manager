#ifndef UTIL_H
#define UTIL_H

#include <pthread.h>
#include <stddef.h>

/* Milliseconds from a monotonic clock. */
long long now_ms(void);

/* Sleeps for ms milliseconds. */
void sleep_ms(int ms);

/* The console's LAN address: the first IPv4 interface up and not loopback. Returns 1 if found. */
int local_ipv4(char *out, size_t n);

/* Starts a thread with a 512 KB stack, named in log lines. The PS5's default stack is far smaller.
 * Returns 1 on success. */
int thread_start(pthread_t *t, void *(*fn)(void *), void *arg, const char *name);



/* Size of a file in bytes, measured on the open file (lseek). The console's stat() has given wrong sizes, so
 * this is the one to trust; -1 when the file cannot be opened. */
long long file_size_of(const char *path);

/* A fingerprint of a small file's content (settings/history files shared by the app and the daemon): when it
 * differs from the one kept at the last read or write, the other process wrote the file. Content, not stat(): the
 * console's stat() is not trusted (0.16.30). 0 when the file cannot be read; reads at most max bytes. */
unsigned long long file_sig(const char *path, size_t max);
unsigned long long buf_sig(const void *buf, size_t len); /* the same fingerprint, of what is about to be written */

/* Speed over a sliding window, for "time left". Samples at most one a second; the caller's lock, if any. */
#define RATEWIN_MAX 61
typedef struct { long long t[RATEWIN_MAX], v[RATEWIN_MAX]; int n; } ratewin_t;
void ratewin_add(ratewin_t *w, long long now, long long value, long long window_ms);
double ratewin_rate(const ratewin_t *w, long long now, long long value); /* units per second, -1: too early to tell */

#endif /* UTIL_H */

