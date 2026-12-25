/* What the PS4's C library lacks or cannot do (it has no /proc and no resolv.conf). Only built for the
 * console -- and only for the OpenOrbis toolchain the main app uses: the ps4-payload-dev/sdk toolchain
 * the daemon (daemon/ps4dm-daemon) uses already provides localtime_r() itself (linking this too is a
 * duplicate-symbol error), so its Makefile does not define PS4DM_NEED_LIBC_SHIMS. */
#ifdef PS4DM_NEED_LIBC_SHIMS
#include <errno.h>
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

extern struct tm *__localtime_r(const time_t *, struct tm *);

struct tm *localtime_r(const time_t *t, struct tm *out)
{
    return __localtime_r(t, out);
}

/* realpath of the C library reads /proc/self/fd, which the console does not have: the path is
 * cleaned by its text (. and .. and repeated slashes) and must exist. Symbolic links stay as they are. */
char *realpath(const char *path, char *resolved)
{
    if (!path || !resolved) {
        errno = EINVAL;
        return NULL;
    }
    char in[PATH_MAX], out[PATH_MAX];
    if (path[0] == '/') {
        snprintf(in, sizeof(in), "%s", path);
    } else {
        char cwd[PATH_MAX];
        if (!getcwd(cwd, sizeof(cwd))) return NULL;
        snprintf(in, sizeof(in), "%s/%s", cwd, path);
    }
    size_t len = 0;
    out[0] = 0;
    char *save = NULL;
    for (char *tok = strtok_r(in, "/", &save); tok; tok = strtok_r(NULL, "/", &save)) {
        if (!strcmp(tok, ".")) continue;
        if (!strcmp(tok, "..")) {
            while (len > 0 && out[len - 1] != '/') len--;
            if (len > 0) len--;
            out[len] = 0;
            continue;
        }
        size_t tl = strlen(tok);
        if (len + 1 + tl >= sizeof(out)) {
            errno = ENAMETOOLONG;
            return NULL;
        }
        out[len++] = '/';
        memcpy(out + len, tok, tl);
        len += tl;
        out[len] = 0;
    }
    if (len == 0) strcpy(out, "/");
    struct stat st;
    if (stat(out, &st) != 0) return NULL;
    strcpy(resolved, out);
    return resolved;
}
#endif

/* 0.16.60: lstat() of OpenOrbis's C library ends in an fstatat() that is an empty stub (always ENOSYS), so inside the app
 * every file "did not exist": a resumed download started over from zero, and a taken name was not seen (reports 3, 4, 6
 * and 27, all with no background service). The kernel's stat() works there. It follows links, which is all the callers
 * need: they only ask whether a name is taken. */
#if defined(PS4DM_NEED_LIBC_SHIMS) || defined(PS4DM_TEST_LSTAT)
#include <sys/stat.h>

int lstat(const char *restrict path, struct stat *restrict st)
{
    return stat(path, st);
}
#endif

/* The ps4-payload-dev/sdk toolchain's libc has the getentropy() *symbol* missing entirely (not just
 * undeclared -- it does not link), unlike OpenOrbis's, which has a working one already: only the
 * daemon's Makefile defines PS4DM_NEED_GETENTROPY_SHIM, never build-ps4.sh. Backed by /dev/urandom,
 * same as tls.c's random_bytes() already falls back to when getentropy() itself fails at runtime. */
#ifdef PS4DM_NEED_GETENTROPY_SHIM
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <unistd.h>

int getentropy(void *buf, size_t buflen)
{
    if (buflen > 256) {
        errno = EIO;
        return -1;
    }
    int fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return -1;
    size_t got = 0;
    unsigned char *p = buf;
    while (got < buflen) {
        ssize_t r = read(fd, p + got, buflen - got);
        if (r <= 0) {
            close(fd);
            return -1;
        }
        got += (size_t)r;
    }
    close(fd);
    return 0;
}
#endif
