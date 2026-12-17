#ifndef PKG_H
#define PKG_H

#include "json.h"

#include <stddef.h>

/* Scans the console's mounted drives for .pkg files and writes {"pkgs":[{path,name,titleid,version,
 * category,size,free}],"capped":bool}. Reads each pkg's param.sfo for the name/title id/version/type.
 * The install itself is relayed to the daemon (/api/fs/install -> dl_relay_install). */
void pkg_list_json(jb_t *b);

/* Reads a PKG's param.sfo: title, title id, version, CATEGORY (gd game, gp update, ac DLC) and its size.
 * Any field may stay "". Returns 1 for a valid PKG. */
int pkg_read_meta(const char *path, char *title, size_t titn, char *titleid, size_t tidn, char *version, size_t vern,
                  char *category, size_t catn, long long *size);
void pkg_meta_json(const char *path, jb_t *b);
/* <state>/icons, where each PKG's icon0.png is kept (the "icon" of pkg_list_json/pkg_meta_json); "" before
 * pkg_init (0.16.26) */
const char *pkg_icon_dir(void);

/* Installing PKGs from within the app is disabled for now (see pkg.c for the full story). The
 * functions kept here are the ones callers elsewhere in the app (the file manager, the main loop)
 * still need; they all do nothing now, so those callers do not need to change if this is picked
 * up again later. */

/* No-op for now: nothing to preload. */
void pkg_preload(void);

/* No-op for now: nothing to load or to start a thread for. Always returns 1. */
int pkg_init(const char *state_dir);

/* No-op for now: nothing to stop. */
void pkg_stop(void);

/* Always 0 for now: nothing is ever installing. */
int pkg_is_active(void);

/* Always 0 for now: nothing is ever installing, so nothing is ever busy. */
int pkg_busy_path(const char *path);

/* No-op for now: nothing tracks paths to update when a file or folder is moved or deleted. */
void pkg_path_changed(const char *from, const char *to);

#endif /* PKG_H */
