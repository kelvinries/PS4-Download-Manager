#ifndef ARCX_H
#define ARCX_H
/* Every kind of archive the app opens, behind one interface: .zip (zipx.c), .7z (arc_7z.c), .tar and its
 * .gz / .xz (arc_tar.c), single .gz / .xz files. The entries come one after another, in the order of the
 * archive, as a solid archive needs; the data of the one just returned is read with arcx_extract. */
#include <stdio.h>
#include "zipx.h"

typedef struct {
    char name[1100];
    int dir, link, encrypted;
    uint64_t usize;
} arcx_entry_t;

typedef struct arcx arcx_t;

/* Opens whatever archive path is, from its contents (not its name). password may be "" or NULL. On failure
 * NULL with *code (ZIPX_*) and err set; ZIPX_NEED_PASSWORD when a password is needed just to read the list. */
arcx_t *arcx_open(const char *path, const char *password, int *code, char *err, size_t errn);
int arcx_parts(const arcx_t *a);
const char *arcx_part(const arcx_t *a, int i);
/* Size of everything in it (an estimate for a .tar.gz or .tar.xz), and of its largest file (0 if not known) */
long long arcx_unpacked(const arcx_t *a);
long long arcx_largest(const arcx_t *a);
/* Some file in it needs a password */
int arcx_encrypted(const arcx_t *a);
/* Next entry: 1 when there is one, 0 at the end, -1 on a failure (*code and err say why) */
int arcx_next(arcx_t *a, arcx_entry_t *e, int *code, char *err, size_t errn);
/* Gives the data of the entry arcx_next returned to sink and checks it. Returns ZIPX_OK or why not. */
int arcx_extract(arcx_t *a, zipx_sink_t sink, void *ctx, char *err, size_t errn);
void arcx_close(arcx_t *a);

/* ---- for the formats ---- */
#include "vfile.h"

struct arcx_ops {
    int (*next)(arcx_t *a, arcx_entry_t *e, int *code, char *err, size_t errn);
    int (*extract)(arcx_t *a, zipx_sink_t sink, void *ctx, char *err, size_t errn);
    void (*close)(arcx_t *a);
};

struct arcx {
    const struct arcx_ops *ops;
    vfile_t *vf;            /* the archive as one file (not for a zip, which has its own) */
    zipx_t *zip;            /* set for a .zip */
    long long unpacked, largest;
    int encrypted;
    char password[256];
};

/* what the formats give back when they open */
arcx_t *tar_open(vfile_t *vf, const char *path, int kind, const char *password, int *code, char *err, size_t errn);
arcx_t *rar_open(vfile_t *vf, const char *path, const char *password, int *code, char *err, size_t errn);
arcx_t *sevenz_open(vfile_t *vf, const char *password, int *code, char *err, size_t errn);
enum { TAR_PLAIN, TAR_GZ, TAR_XZ };

static inline void arcx_say(char *err, size_t n, const char *text)
{
    if (err && n) snprintf(err, n, "%s", text);
}

#include <stdio.h>
#endif
