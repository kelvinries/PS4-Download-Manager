#ifndef VFILE_H
#define VFILE_H
/* An archive that may be cut in parts, read as one file. */
#include "bs.h"

typedef struct vfile vfile_t;

/* Opens the files in order as one. The paths are copied. NULL on failure. */
vfile_t *vf_open(char *const *paths, int n);
void vf_close(vfile_t *v);
long long vf_size(const vfile_t *v);
int vf_parts(const vfile_t *v);
const char *vf_part(const vfile_t *v, int i);
long long vf_part_start(const vfile_t *v, int i); /* where part i starts in the joined file */
/* 1 when all n bytes at off were read */
int vf_read_at(vfile_t *v, void *buf, size_t n, long long off);
/* A stream of the bytes off .. off+len. It does not own the file. */
bs_t *vf_range(vfile_t *v, long long off, long long len);

/* For a file that may be one cut in pieces, name.ext.001 .002 ... (any of them may be given): the paths in
 * order. A file that is not like that is a list of one. NULL with *why set when a piece is missing.
 * Free with vf_free_list. */
char **vf_find_pieces(const char *path, int *count, char *why, size_t whyn);
void vf_free_list(char **list, int n);
/* The file in dir called name, in any case. Returns a path (free it) or NULL. */
char *vf_find_ci(const char *dir, const char *want);

#endif
