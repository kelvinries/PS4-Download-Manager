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

/* 0.16.58, the smart install queue: what a PKG is, for putting it in its place -- per game (title id), the game first,
 * then its updates from the oldest version, then its DLCs; different games keep the order they came in. */
typedef struct {
    char tid[16];  /* "CUSA12401", or "" when unknown */
    int rank;      /* auto_category_rank */
    char ver[16];  /* APP_VER / VERSION, "01.05" */
} auto_qkey_t;
/* Reads path's param.sfo into k; 0 when it is not a PKG that can be read (k then sorts as unknown, at the end). */
int auto_qkey_of(const char *path, auto_qkey_t *k);
/* Compares two versions ("01.05" < "01.10" < "2.00"), numbers part by part: <0, 0, >0. */
int auto_ver_cmp(const char *a, const char *b);
/* Where k goes in a queue q[0..n-1]: before the first entry of the same game that must come after it, else at the end. */
int auto_queue_place(const auto_qkey_t *q, int n, const auto_qkey_t *k);
/* For the auto steps: 1 while a download that is still going has tid in its name (the game an update or DLC waits for).
 * The daemon's downloads by default; tests set their own. */
/* 0.16.59: a game (title id) was installed -- a paused or failed download of it no longer holds its updates/DLCs */
void auto_note_game_installed(const char *tid);
void auto_set_pending_check(int (*fn)(const char *tid));
/* 0.16.59: 1 while an archive marked "extract and install" still downloads (its content is not known yet); tests set their own */
void auto_set_pending_archive_check(int (*fn)(void));

/* How the daemon installs: install(json) as dl_set_install_handler()'s handler; busy() is 1 while an
 * install runs. own_titleid is never installed (installing the app over itself broke it). */
void auto_init(int (*install)(const char *json), int (*busy)(void), const char *own_titleid);
/* where needpw.json goes (the archives waiting for their password, for the page and the TV) */
void auto_set_state_dir(const char *dir);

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
