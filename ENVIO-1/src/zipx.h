#ifndef ZIPX_H
#define ZIPX_H

#include <stddef.h>
#include <stdint.h>

/* A reader of .zip files with no library behind it: the central directory (also zip64), stored and
 * deflated entries, and the classic ZipCrypto password. AES encryption and other methods are named as not
 * supported. A zip split in parts (name.z01 ... name.zip, or name.zip.001 ...) is read from any of its parts. */

enum { ZIPX_OK, ZIPX_BAD, ZIPX_UNSUPPORTED, ZIPX_NEED_PASSWORD, ZIPX_WRONG_PASSWORD, ZIPX_IO, ZIPX_SINK, ZIPX_MEM, ZIPX_MISSING };

typedef struct {
    char *name;
    int method, flags, dir, link, encrypted, aes;
    uint32_t crc;
    uint16_t dostime;
    uint64_t csize, usize, off;  /* packed size, size, where its local header is */
} zipx_entry_t;

typedef struct zipx zipx_t;

/* Receives what an entry unpacks to, in order. Returns 0 to stop (the extraction then ends with ZIPX_SINK). */
typedef int (*zipx_sink_t)(void *ctx, const uint8_t *data, size_t n);

/* The parts of the archive, in order: one for an ordinary zip. */
int zipx_parts(const zipx_t *z);
const char *zipx_part(const zipx_t *z, int i);

/* Opens a zip. NULL with *code and err set on failure. */
zipx_t *zipx_open(const char *path, int *code, char *err, size_t errn);
int zipx_count(const zipx_t *z);
const zipx_entry_t *zipx_entry(const zipx_t *z, int i);
/* Sum of the sizes of the files in it. */
long long zipx_unpacked(const zipx_t *z);
/* Unpacks entry i into sink and checks its size and CRC-32. Returns ZIPX_OK or why not (err says). */
int zipx_extract(zipx_t *z, int i, const char *password, zipx_sink_t sink, void *ctx, char *err, size_t errn);
void zipx_close(zipx_t *z);

#endif /* ZIPX_H */
