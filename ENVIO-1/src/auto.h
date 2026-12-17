#ifndef AUTO_H
#define AUTO_H

#include <stddef.h>

/* "Download, extract and install" (0.15.80). A download marked with dl_set_after() is handed here when it
 * finishes. Runs in the daemon only: a .pkg is installed; an archive is extracted into a new folder next to
 * it (after every download still writing in that folder is done) and the .pkg files found inside are then
 * installed one at a time -- games first, then updates, then DLC. Nothing here runs at the moment it is
 * called: auto_tick(), from the daemon's loop, moves the steps on. */

/* What a file is: AUTO_PKG, AUTO_ARCHIVE (any part of one) or AUTO_OTHER, by its name. */
enum { AUTO_OTHER, AUTO_PKG, AUTO_ARCHIVE };
int auto_kind(const char *name);

/* The name of the archive a part belongs to, without the part's own suffix and extension
 * ("Game.part2.rar" and "Game.part1.rar" -> "Game"), so the parts of one archive are extracted once. */
void auto_set_key(const char *name, char *out, size_t n);

/* Install order for a PKG's CATEGORY: game ("gd") 0, update ("gp") 1, DLC ("ac") 2, anything else 3. */
int auto_category_rank(const char *category);

/* How the daemon installs: install(json) as dl_set_install_handler()'s handler; busy() is 1 while an
 * install runs. own_titleid is never installed (installing the app over itself broke it). */
void auto_init(int (*install)(const char *json), int (*busy)(void), const char *own_titleid);

/* A download marked "after" finished at path. password is for the archive ("" for none); with del_archive
 * the archive's parts are deleted once it was all extracted and checked. */
void auto_on_download(const char *path, const char *password, int del_archive);

/* From the extraction job when it ends (extract_set_done_hook): ok, the archive and the folder made. */
void auto_on_extracted(int ok, const char *archive, const char *out);

/* Moves the steps on; ~4x a second from the daemon's loop. */
void auto_tick(void);

/* 1 while a step waits or runs. */
int auto_is_active(void);

#endif /* AUTO_H */
