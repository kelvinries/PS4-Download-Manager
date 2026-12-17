#include "vfile.h"
#include "log.h"
#include "util.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

struct vfile {
    char **path;
    long long *size, *start, total;
    int n, cur, fd;
};

vfile_t *vf_open(char *const *paths, int n)
{
    vfile_t *v = calloc(1, sizeof(*v));
    if (!v) return NULL;
    v->path = calloc((size_t)n, sizeof(char *));
    v->size = calloc((size_t)n, sizeof(long long));
    v->start = calloc((size_t)n, sizeof(long long));
    v->cur = -1;
    v->fd = -1;
    if (!v->path || !v->size || !v->start) goto bad;
    for (int i = 0; i < n; i++) {
        struct stat st;
        v->path[i] = strdup(paths[i]);
        if (!v->path[i] || stat(paths[i], &st) != 0) goto bad;
        v->n = i + 1;
        v->start[i] = v->total;
        long long sz = file_size_of(paths[i]);
        if (sz < 0) goto bad;
        if (sz != (long long)st.st_size) log_line("vfile: stat says %lld bytes, the file has %lld (%s)", (long long)st.st_size, sz, paths[i]);
        v->size[i] = sz;
        v->total += sz;
    }
    v->n = n;
    return v;
bad:
    vf_close(v);
    return NULL;
}

void vf_close(vfile_t *v)
{
    if (!v) return;
    if (v->fd >= 0) close(v->fd);
    for (int i = 0; i < v->n; i++) free(v->path[i]);
    free(v->path);
    free(v->size);
    free(v->start);
    free(v);
}

long long vf_size(const vfile_t *v) { return v->total; }
int vf_parts(const vfile_t *v) { return v->n; }
const char *vf_part(const vfile_t *v, int i) { return v->path[i]; }
long long vf_part_start(const vfile_t *v, int i) { return v->start[i]; }

static int pread_all(int fd, uint8_t *p, size_t n, long long off)
{
    while (n) {
        ssize_t r = pread(fd, p, n, (off_t)off);
        if (r <= 0) return 0;
        p += r;
        n -= (size_t)r;
        off += r;
    }
    return 1;
}

int vf_read_at(vfile_t *v, void *buf, size_t n, long long off)
{
    uint8_t *p = buf;
    if (off < 0 || off + (long long)n > v->total) return 0;
    while (n) {
        int i = v->cur;
        if (i < 0 || off < v->start[i] || off >= v->start[i] + v->size[i]) {
            i = -1;
            for (int k = 0; k < v->n; k++)
                if (off >= v->start[k] && off < v->start[k] + v->size[k]) {
                    i = k;
                    break;
                }
            if (i < 0) return 0;
            if (v->fd >= 0) close(v->fd);
            v->fd = open(v->path[i], O_RDONLY);
            v->cur = i;
            if (v->fd < 0) return 0;
        }
        long long in_part = off - v->start[i];
        size_t can = (size_t)(v->size[i] - in_part);
        if (can > n) can = n;
        if (!pread_all(v->fd, p, can, in_part)) return 0;
        p += can;
        n -= can;
        off += (long long)can;
    }
    return 1;
}

/* ---- a range as a stream ---- */

typedef struct {
    bs_t b;
    vfile_t *v;
    long long pos, end;
} range_t;

static long range_read(bs_t *b, uint8_t *buf, size_t n)
{
    range_t *r = (range_t *)b;
    if (r->pos >= r->end) return 0;
    if ((long long)n > r->end - r->pos) n = (size_t)(r->end - r->pos);
    if (n > 256 * 1024) n = 256 * 1024;
    if (!vf_read_at(r->v, buf, n, r->pos)) return bs_fail(b, BS_IO, "the archive could not be read from the drive");
    r->pos += (long long)n;
    return (long)n;
}

static long long range_skip(bs_t *b, uint64_t n)
{
    range_t *r = (range_t *)b;
    long long have = r->end - r->pos;
    if ((long long)n > have) n = (uint64_t)have;
    r->pos += (long long)n;
    return (long long)n;
}

static void range_close(bs_t *b) { free(b); }

bs_t *vf_range(vfile_t *v, long long off, long long len)
{
    range_t *r = calloc(1, sizeof(*r));
    if (!r) return NULL;
    r->b.read = range_read;
    r->b.skip = range_skip;
    r->b.close = range_close;
    r->v = v;
    r->pos = off;
    r->end = off + len;
    return &r->b;
}

/* ---- the pieces ---- */

char *vf_find_ci(const char *dir, const char *want)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char *found = NULL;
    while (d && !found && (e = readdir(d)) != NULL) {
        if (strcasecmp(e->d_name, want)) continue;
        size_t n = strlen(dir) + strlen(e->d_name) + 2;
        found = malloc(n);
        if (found) snprintf(found, n, "%s/%s", dir, e->d_name);
    }
    if (d) closedir(d);
    return found;
}

void vf_free_list(char **list, int n)
{
    for (int i = 0; list && i < n; i++) free(list[i]);
    free(list);
}

char **vf_find_pieces(const char *path, int *count, char *why, size_t whyn)
{
    char dir[1100], name[300], base[300], want[340];
    const char *slash = strrchr(path, '/');
    char **list = calloc(1002, sizeof(*list));
    if (!list) return NULL;
    snprintf(dir, sizeof(dir), "%.*s", slash ? (int)(slash - path) : 1, slash ? path : ".");
    snprintf(name, sizeof(name), "%s", slash ? slash + 1 : path);
    size_t nl = strlen(name);
    const char *dot = strrchr(name, '.');
    size_t dl = dot ? strlen(dot + 1) : 0;
    int cut = dot && dl >= 3 && strspn(dot + 1, "0123456789") == dl;
    *count = 0;
    if (!cut) {
        list[0] = strdup(path);
        *count = list[0] ? 1 : 0;
        if (!list[0]) {
            free(list);
            return NULL;
        }
        return list;
    }
    int given = atoi(dot + 1);
    snprintf(base, sizeof(base), "%.*s", (int)(nl - dl - 1), name);
    for (int k = 1; k <= 1000; k++) {
        snprintf(want, sizeof(want), "%s.%0*d", base, (int)dl, k);
        char *p = vf_find_ci(dir, want);
        if (!p) break;
        list[(*count)++] = p;
    }
    if (*count < given || *count == 0) {
        if (why && whyn) snprintf(why, whyn, "a part of the archive is missing (%.*s.%0*d)", 120, base, (int)dl, *count + 1);
        vf_free_list(list, *count);
        *count = 0;
        return NULL;
    }
    return list;
}
