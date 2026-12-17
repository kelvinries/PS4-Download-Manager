#include "arcx.h"

#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ---------------------------------------------------------------- .zip, through zipx */

typedef struct {
    arcx_t a;
    int idx;
    char password[256];
} zip_t;

static int zip_next(arcx_t *a, arcx_entry_t *e, int *code, char *err, size_t errn)
{
    zip_t *z = (zip_t *)a;
    (void)code; (void)err; (void)errn;
    if (z->idx + 1 >= zipx_count(a->zip)) return 0;
    const zipx_entry_t *x = zipx_entry(a->zip, ++z->idx);
    memset(e, 0, sizeof(*e));
    snprintf(e->name, sizeof(e->name), "%s", x->name);
    e->dir = x->dir;
    e->link = x->link;
    e->encrypted = x->encrypted;
    e->usize = x->dir ? 0 : x->usize;
    return 1;
}

static int zip_extract(arcx_t *a, zipx_sink_t sink, void *ctx, char *err, size_t errn)
{
    zip_t *z = (zip_t *)a;
    return zipx_extract(a->zip, z->idx, z->password, sink, ctx, err, errn);
}

static void zip_close(arcx_t *a)
{
    zip_t *z = (zip_t *)a;
    zipx_close(a->zip);
    memset(z->password, 0, sizeof(z->password));
    free(z);
}

static const struct arcx_ops zip_ops = { zip_next, zip_extract, zip_close };

static arcx_t *zip_open(const char *path, const char *password, int *code, char *err, size_t errn)
{
    zipx_t *x = zipx_open(path, code, err, errn);
    if (!x) return NULL;
    zip_t *z = calloc(1, sizeof(*z));
    if (!z) {
        zipx_close(x);
        *code = ZIPX_MEM;
        return NULL;
    }
    z->a.ops = &zip_ops;
    z->a.zip = x;
    z->idx = -1;
    snprintf(z->password, sizeof(z->password), "%s", password ? password : "");
    z->a.unpacked = zipx_unpacked(x);
    for (int i = 0; i < zipx_count(x); i++) {
        const zipx_entry_t *e = zipx_entry(x, i);
        if ((long long)e->usize > z->a.largest && !e->dir) z->a.largest = (long long)e->usize;
        if (e->encrypted && !e->dir) z->a.encrypted = 1;
    }
    return &z->a;
}

/* ---------------------------------------------------------------- the front */

arcx_t *arcx_open(const char *path, const char *password, int *code, char *err, size_t errn)
{
    uint8_t m[8] = { 0 };
    int n = 0;
    char **pieces;
    *code = ZIPX_BAD;
    if (err && errn) err[0] = 0;
    pieces = vf_find_pieces(path, &n, err, errn);
    if (!pieces) {
        *code = err && err[0] ? ZIPX_MISSING : ZIPX_MEM;
        return NULL;
    }
    vfile_t *vf = vf_open(pieces, n);
    vf_free_list(pieces, n);
    if (!vf) {
        *code = ZIPX_IO;
        arcx_say(err, errn, "the archive could not be opened");
        return NULL;
    }
    if (vf_size(vf) < 4 || !vf_read_at(vf, m, vf_size(vf) < 8 ? (size_t)vf_size(vf) : 8, 0)) {
        vf_close(vf);
        arcx_say(err, errn, "this file is too small to be an archive");
        return NULL;
    }
    if (!memcmp(m, "7z\xBC\xAF\x27\x1C", 6)) return sevenz_open(vf, password, code, err, errn);
    if (m[0] == 0x1f && m[1] == 0x8b) return tar_open(vf, path, TAR_GZ, password, code, err, errn);
    if (!memcmp(m, "\xFD" "7zXZ", 6)) return tar_open(vf, path, TAR_XZ, password, code, err, errn);
    /* a zip: by its first bytes, or by its name for the parts of one split in disks (they start with data) */
    const char *dot = strrchr(path, '.');
    int zipname = dot && (!strcasecmp(dot, ".zip") || (dot[1] == 'z' && strlen(dot) >= 4 && strspn(dot + 2, "0123456789") == strlen(dot + 2)) ||
                          (dot[1] == 'Z' && strlen(dot) >= 4 && strspn(dot + 2, "0123456789") == strlen(dot + 2)));
    if ((m[0] == 'P' && m[1] == 'K') || (zipname && memcmp(m, "Rar!", 4))) {
        vf_close(vf);
        return zip_open(path, password, code, err, errn);
    }
    if (!memcmp(m, "Rar!", 4)) return rar_open(vf, path, password, code, err, errn);
    const char *why = NULL;
    if (!memcmp(m, "BZh", 3)) why = "bzip2 archives are not supported";
    else if (!memcmp(m, "\x28\xB5\x2F\xFD", 4)) why = "zstd archives are not supported";
    if (why) {
        vf_close(vf);
        *code = ZIPX_UNSUPPORTED;
        arcx_say(err, errn, why);
        return NULL;
    }
    return tar_open(vf, path, TAR_PLAIN, password, code, err, errn);
}

int arcx_parts(const arcx_t *a) { return a->zip ? zipx_parts(a->zip) : vf_parts(a->vf); }
const char *arcx_part(const arcx_t *a, int i) { return a->zip ? zipx_part(a->zip, i) : vf_part(a->vf, i); }
long long arcx_unpacked(const arcx_t *a) { return a->unpacked; }
long long arcx_largest(const arcx_t *a) { return a->largest; }
int arcx_encrypted(const arcx_t *a) { return a->encrypted; }

int arcx_next(arcx_t *a, arcx_entry_t *e, int *code, char *err, size_t errn)
{
    return a->ops->next(a, e, code, err, errn);
}

int arcx_extract(arcx_t *a, zipx_sink_t sink, void *ctx, char *err, size_t errn)
{
    return a->ops->extract(a, sink, ctx, err, errn);
}

void arcx_close(arcx_t *a)
{
    if (a) a->ops->close(a);
}
