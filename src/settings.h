#ifndef SETTINGS_H
#define SETTINGS_H

#include "json.h"

#include <stddef.h>

#define SETTINGS_KEY_MAX 128

/* Loads state_dir/settings.json. */
void settings_init(const char *state_dir);
/* Re-reads settings.json if the other process (app or daemon) wrote it since; 1 when it did. Cheap (reads a few
 * KB); the daemon calls it every ~2 s, the app on each /api/state (0.16.30). */
int settings_refresh(void);

/* The speed limit of all downloads together, in bytes a second; 0 for none. */
long long settings_limit(void);

/* Changes and saves it. */
void settings_set_limit(long long bytes);

/* Adds a folder to the favourites, or takes it out. Returns 0 with err set. */
int settings_favorite(const char *path, int on, char *err, size_t errn);

/* A folder was moved to `to`, or deleted when to is NULL: the favourites inside it follow. */
void settings_path_changed(const char *from, const char *to);

/* "settings":{"limit","favorites":[...]} for /api/state. */
void settings_json(jb_t *b);

/* Copies the TorBox key ("" for none). Returns 1 when there is one. */
int settings_torbox_key(char *out, size_t n);

/* Saves the TorBox key; "" removes it. */
void settings_set_torbox_key(const char *key);

/* The page's code. The TV shows a 4-digit code, new at every start of the app; with the guard on, the page asks for it
 * (HTTP Basic, user name empty). Nothing to create, remember or recover: the code is always on the TV. */
int settings_guard_on(void);
void settings_set_guard(int on);

/* Check the certificates of HTTPS sites (console build): a site whose certificate is not valid is refused. Off by default: the
 * certificate is still looked at and the result goes to the log, but the download goes on. */
int settings_verify_certs(void);
void settings_set_verify_certs(int on);

/* Copies the code (4 digits) into out, at least 8 bytes. */
void settings_code(char *out, size_t n);

/* 1 when given is the code, or the guard is off. A wrong value that differs from the last wrong one counts as a try, and
 * after 5 tries the code changes (a device that keeps sending the same old code counts once). */
int settings_code_ok(const char *given);


/* Downloads at the same time (1 to 3), the trash switch, and the time window: with it on, queued downloads only start between
 * sched_from and sched_to (local hours; the page tells the zone). Always allowed while the console's clock is not set. */
int settings_parallel(void);
int settings_trash_on(void);
/* 1 (the default): a download whose link fails as a page or crawls is handed to TorBox by itself, if TorBox takes its site */
int settings_tb_fallback(void);
/* 0.16.54: connections of a new download that does not ask for a number (1 to 32, 32 by default; Issue #7) */
int settings_conns(void);
int settings_may_start(void);

/* Applies the keys of a JSON object (parallel, sched_on, sched_from, sched_to, tz, trash) that are present, and saves. */
void settings_apply(const char *js);

/* The settings as a JSON object to save as a file (no TorBox key, no code), and the way back: applies limit, verify, the
 * keys of settings_apply and the favourites that exist on this console. Returns how many favourites were taken, or -1 when
 * the text has none of those keys. */
void settings_export(jb_t *b);
int settings_import(const char *js);

#endif /* SETTINGS_H */
