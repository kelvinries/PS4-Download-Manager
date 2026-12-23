#ifndef EXTRACT_H
#define EXTRACT_H

#include <stddef.h>

/* Starts a file job that extracts the archive path belongs to: into a new folder inside `to`, or straight
 * into `to` without subfolder, where nothing that exists is replaced (a loose file whose name is taken gets
 * "name (1).ext"; a folder whose name is taken stops the job). With delete_after, its parts are
 * deleted once everything was extracted and checked. Returns 0 with err set. */
int extract_start(const char *path, const char *to, const char *password, int subfolder, int delete_after,
                  char *err, size_t errn);

/* App side, before handing an extraction to the daemon (0.15.33): opens the archive here just to see
 * whether it needs a password it was not given (or got a wrong one, for the formats that can tell
 * at once) -- the daemon has no page to ask on. Returns 1 when it can be handed over, else 0 with
 * err set and code "need_password", "wrong_password" or "" (any other reason). */
int extract_check(const char *path, const char *to, const char *password, char *code, size_t coden, char *err,
                  size_t errn);

/* Daemon side: applies a relayed {"cmd":"extract","path","to","password","subfolder","delete"} (see
 * dl_set_extract_handler()). Returns 0 while another file job runs (try again later), 1 otherwise. */
int extract_apply_json(const char *json);

/* Called from the extraction job when it ends, whatever the end: ok, the archive, and the folder it made
 * (with a subfolder) or the target. Used by the "download, extract, install" steps (auto.c). */
void extract_set_done_hook(void (*fn)(int ok, const char *archive, const char *out));

/* For that hook, about the extraction that just ended: did it make a new folder (then all in it came out of the
 * archive), and the packages that came out (up to 16), as paths inside out; NULL past the last. */
int extract_last_made_folder(void);
const char *extract_last_pkg(int i);

#endif /* EXTRACT_H */
