/* See pkgdel.h */
#include "pkgdel.h"
#include "fs.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define BLOCK 65536
#define PLACES 64
#define DPATH 1200

static int read_at(int fd, unsigned char *b, size_t n, long long at)
{
    if (lseek(fd, (off_t)at, SEEK_SET) != (off_t)at) return 0;
    for (size_t got = 0; got < n;) {
        ssize_t r = read(fd, b + got, n - got);
        if (r <= 0) return 0;
        got += (size_t)r;
    }
    return 1;
}

/* 1 the same, 0 not, -1 b is not there. Sizes come from lseek: stat's st_size is wrong in some places of the PS4 */
static int same_file(int a, const char *pb, char *why, size_t n)
{
    int b = open(pb, O_RDONLY);
    if (b < 0) return -1;
    int ok = 0;
    unsigned char *x = malloc(BLOCK * 2);
    struct stat sa, sb;
    long long za = lseek(a, 0, SEEK_END), zb = lseek(b, 0, SEEK_END);
    if (!x) snprintf(why, n, "no memory to compare");
    else if (fstat(a, &sa) != 0 || fstat(b, &sb) != 0 || (sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino))
        snprintf(why, n, "the PKG is the installed copy itself (%s)", pb);
    else if (za <= 0 || za != zb) snprintf(why, n, "%s has %lld bytes, the PKG has %lld", pb, zb, za);
    else {
        ok = 1;
        long long last = za > BLOCK ? za - BLOCK : 0;
        size_t len = za > BLOCK ? BLOCK : (size_t)za;
        for (int i = 0; ok && i <= PLACES + 1; i++) {
            long long at = last / (PLACES + 1) * i;
            if (i == PLACES + 1) at = last;
            if (!read_at(a, x, len, at) || !read_at(b, x + BLOCK, len, at) || memcmp(x, x + BLOCK, len)) {
                snprintf(why, n, "%s is different at byte %lld", pb, at);
                ok = 0;
            }
        }
    }
    free(x);
    close(b);
    return ok;
}

int pkgdel_installed(const char *root, const char *pkg, char *why, size_t n)
{
    snprintf(why, n, "no installed copy was found");
    if (strstr(pkg, "/user/app/") || strstr(pkg, "/user/patch/") || strstr(pkg, "/user/addcont/")) {
        snprintf(why, n, "it is in the PS4's own folder of installed games");
        return 0;
    }
    int fd = open(pkg, O_RDONLY), ok = 0;
    if (fd < 0) {
        snprintf(why, n, "the PKG could not be opened (%s)", strerror(errno));
        return 0;
    }
    unsigned char h[0x80];
    char cid[37]; /* UP0006-CUSA14204_00-CUR0010000000000: the title id and the DLC's label name the folders */
    int valid = read_at(fd, h, sizeof(h), 0) && !memcmp(h, "\x7f" "CNT", 4);
    memcpy(cid, h + 0x40, 36);
    cid[36] = 0;
    for (int i = 0; valid && i < 36; i++)
        if (!(i == 6 || i == 19 ? cid[i] == '-' : isalnum((unsigned char)cid[i]) || cid[i] == '_')) valid = 0;
    if (!valid) snprintf(why, n, "it is not a PKG this can read");
    static const char *const drive[] = {"", "/mnt/ext0", "/mnt/ext1"}; /* the PS4's own drive, the extended storage */
    for (int d = 0; valid && !ok && d < 3; d++) {
        for (int k = 0; !ok && k < 3; k++) { /* the kind is not asked: only the right one can match */
            char p[DPATH];
            if (k == 0) snprintf(p, sizeof(p), "%s%s/user/app/%.9s/app.pkg", root, drive[d], cid + 7);
            else if (k == 1) snprintf(p, sizeof(p), "%s%s/user/patch/%.9s/patch.pkg", root, drive[d], cid + 7);
            else snprintf(p, sizeof(p), "%s%s/user/addcont/%.9s/%.16s/ac.pkg", root, drive[d], cid + 7, cid + 20);
            ok = same_file(fd, p, why, n) == 1;
            if (ok) snprintf(why, n, "%s", p);
        }
    }
    close(fd);
    return ok;
}

int pkgdel_after_install(const char *root, const char *pkg, int tries, char *why, size_t n)
{
    int ok = 0;
    for (int i = 0; i < tries && !ok; i++) {
        if (i) sleep(1);
        ok = pkgdel_installed(root, pkg, why, n);
    }
    if (!ok) return 0;
    if (fs_path_busy(pkg)) {
        snprintf(why, n, "a download or a file job is using it");
        return 0;
    }
    if (unlink(pkg) != 0) {
        snprintf(why, n, "it could not be deleted (%s)", strerror(errno));
        return 0;
    }
    fs_tell_changed(pkg, NULL);
    return 1;
}
