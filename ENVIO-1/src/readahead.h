#ifndef READAHEAD_H
#define READAHEAD_H
/* Wraps a stream so a background thread keeps reading further chunks of it while the caller works with
 * what has already been read: the next disk read overlaps the current decrypt/decompress/write, instead
 * of waiting for it. Nothing about what bytes come out changes; only when the disk is touched. */
#include "bs.h"

#include <stddef.h>

/* Takes ownership of src (closing the wrapper closes src too). chunk is how much the background thread
 * reads at a time (it is still given back through read() in whatever pieces the caller asks for).
 * Always returns a usable stream: src itself, unchanged, if the wrapper could not be started. */
bs_t *readahead_open(bs_t *src, size_t chunk);

#endif
