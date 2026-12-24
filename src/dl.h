#ifndef DL_H
#define DL_H

#include "http.h"
#include "json.h"

#include <stddef.h>

#define DL_MAX_CONNS 64

/* Call before dl_init(), only from the standalone daemon binary (daemon/ps4dm-daemon): makes this
 * side, once active, also touch state_dir/daemon.heartbeat and apply commands left in
 * state_dir/inbox/ by a passive app. The app itself never calls this. */
void dl_daemon_mode(void);

/* Loads the queue from state_dir/queue.json and starts the scheduler. Returns 1 on success. */
int dl_init(const char *state_dir);

/* Stops the downloads and the scheduler, saving where each one is so the next start resumes it. */
void dl_stop(void);

/* Queues a download into folder dir (name may be "" to take the server's), with what the
 * browser sends with it (opts, NULL for nothing). Returns its id, or 0 with err set. */
int dl_add(const char *url, const char *dir, const char *name, int conns, int insecure, const http_opts_t *opts, char *err,
           size_t errn);

/* The SHA-256 (64 hex digits) the user expects for a download: when it finishes the file is compared (the JSON field "sha":
 * 0 none, 1 checking, 2 matches, 3 different). Returns 0 when it is not 64 characters or the download does not exist. */
int dl_set_sha256(int id, const char *hex);

/* Marks a download to be extracted (an archive) and its PKGs installed when it finishes -- or installed,
 * when it is a PKG (auto.c, daemon only). The password is kept in memory only. id < 0 is a pending passive
 * dl_add(), as for dl_set_sha256(). Returns 1 on success. */
int dl_set_after(int id, int del_archive, const char *password);

/* Daemon side: what runs when a download marked with dl_set_after() finishes (auto_on_download). */
void dl_set_done_handler(void (*fn)(const char *path, const char *password, int del_archive));

/* Pauses a running or queued download. Returns 1 on success. */
int dl_pause(int id);

/* Queues a paused download again. Returns 1 on success. */
int dl_resume(int id);
/* 0.16.54: a download's connections (1..64); a running one goes on from where it is with the new number */
int dl_set_conns(int id, int n);

/* Queues a failed (or paused) download again; insecure 0/1 changes its certificate check, -1 keeps it. */
/* pass: the file's password to try (NULL keeps the one it has) */
int dl_retry(int id, int insecure, const char *pass);

/* A new link for a paused or failed download, which is then queued. Without opts it keeps the ones it has only
 * if the link is on the same host. open is whether to open it if it is a page. Returns 1, or 0 with err set. */
int dl_set_url(int id, const char *url, const http_opts_t *opts, int open, char *err, size_t errn);


/* The link of a paused or failed download, and whether it takes any certificate. Returns 1 if there is one. */
int dl_get_url(int id, char *url, size_t n, int *insecure);

/* Cancels a download and deletes its temporary files; a finished one only leaves the list. */
int dl_remove(int id);

/* What the TorBox hand-over looks at in each download */
typedef struct {
    int id, running, failed, page_error, pass_error, cert_error, after, after_del, conns;
    long long done, size;
    char url[HTTP_URL_MAX], dir[1024];
} dl_snap_t;

/* Copies up to max downloads into out; returns how many. */
int dl_snapshot(dl_snap_t *out, int max);

/* Removes every done or failed download from the list in one shot (same per-item behavior as
 * dl_remove(): a done one's file is left alone, a failed one's partial file is deleted). Queued,
 * paused and running downloads are untouched. Does not touch the separate history.json log (the
 * "History" tab keeps showing what finished) -- this only frees up the fixed-size in-memory list
 * (MAX_DL slots) that done/failed entries otherwise occupy forever with no per-item way to clear
 * them, which is what silently filled it up and blocked every new add on real hardware (08/12).
 * Returns how many were removed. */
int dl_clear_finished(void);

/* The background service's log (daemon.txt and its .old): it empties its own; with none running, the files here. 0 when the
 * service could not be asked */
int dl_clear_daemon_log(void);

/* Only meaningful in the app build: tries to load a daemon itself, right now, the exact same way the
 * app's own startup already tries once automatically (see dl_self_load_daemon() in dl.c) -- for the
 * one case that cannot cover, GoldHEN only being activated after the app was already open. A no-op
 * (returns 0, with a message saying so) if a daemon already looks alive, or if this binary has none
 * embedded, or if GoldHEN's own loader cannot be reached right now. err may be NULL. Returns 1 only
 * if a daemon looks alive right after sending. */
int dl_self_load_daemon_now(char *err, size_t errn);

/* 1 when a daemon (another process) owns the queue and this side only shows it and relays what the
 * user does to it through state_dir/inbox/ -- see daemon/README.md. */
int dl_is_passive(void);

/* 0.16.54: why the background service is or isn't running (the app only). */
enum { DL_DIAG_NONE, DL_DIAG_OK, DL_DIAG_NO_IP, DL_DIAG_NO_GOLDHEN, DL_DIAG_SEND_FAILED, DL_DIAG_NOT_STARTED,
       DL_DIAG_STOPPED, DL_DIAG_LATE, DL_DIAG_NO_ELF };
/* The code, and a detail in English (an error, the daemon's last log line) in detail. */
int dl_daemon_diag(char *detail, size_t n);
/* "ok", "no_goldhen", ... for the page */
const char *dl_diag_key(int code);

/* 0.16.54: checks a link without downloading it, in the background (the page's link box). 0 if not a link. */
int dl_linkcheck_start(const char *url);
/* {"state":"idle|checking|done","url","ok","status","page","one_shot","pass","resolved","size","name","error"} */
void dl_linkcheck_json(jb_t *b);

/* Passive side only (0.15.33, experimental): hands an extraction to the daemon through inbox/, as
 * {"cmd":"extract",...}, password included -- the daemon then runs it with extract_start(), so it
 * keeps going with the app closed and a game open. Takes the paths as the user gave them (the daemon
 * resolves them itself). Returns 1, or 0 with err set. */
int dl_relay_extract(const char *path, const char *to, const char *password, int subfolder, int delete_after, long long tag,
                     char *err, size_t errn);
/* Passive: the job the daemon runs or just finished (its fsjob.json), for the TV -- same fields as
 * fs_job_view(). 0 when there is none, or it ended over a minute ago. (0.16.22) */
/* 0.16.59: the PKG being installed (or finished in the last minute), for the TV; 0 when none */
/* The archives waiting for their password (the daemon's needpw.json): how many, and the first one's file name */
int dl_needpw_view(char *name, size_t namen);
int dl_install_view(char *name, size_t namen, int *state, int *percent, int *queued, unsigned *err, long long *eta);
int dl_daemon_job_view(char *op, size_t opn, int *state, char *cur, size_t curn, long long *done, long long *total,
                       long long *eta);

/* Daemon side: what applies a relayed {"cmd":"extract",...} (the daemon passes extract_apply_json).
 * The handler returns 1 when the command is used up (started, or failed for good -- it logs why) and 0
 * to keep the file in inbox/ and try again on a later tick (another file job still running). Without
 * a handler, such a command is only logged and dropped. */
void dl_set_extract_handler(int (*fn)(const char *json));

/* Passive side only (0.15.40): hands a PKG install to the daemon through inbox/, as
 * {"cmd":"install","path":...} -- only the daemon can install (it elevates authid and drives BGFT).
 * The pkg must already be on the console (a /data path; the daemon rewrites it to /user/data). Returns
 * 1, or 0 with err set. */
/* 0.16.13: hands a copy/move/delete ("copy", "move", "delete") to the daemon, which is not sandboxed and so
 * can touch files the app gets EPERM on. tag comes back as the job's "id" in fsjob.json. */
int dl_relay_fileop(const char *op, const char *const *paths, int n, const char *to, long long tag, char *err, size_t errn);
/* 0.16.13: rename ("rename", path, new name) or new folder ("mkdir", path) done by the daemon; waits for
 * its answer (a few seconds at most) and returns it, err set on failure */
int dl_relay_fsop(const char *op, const char *path, const char *name, char *err, size_t errn);
/* Passive: after dl_add() (and dl_set_sha256/dl_set_after on its pending id), waits up to wait_ms for the
 * daemon to say whether it took that download. 1 taken (*real_id = its id), 0 refused (err = why), -1 no
 * answer yet (still pending: it shows up in the list if it was taken). (0.16.19) */
int dl_wait_add_answer(int wait_ms, int *real_id, char *err, size_t errn);
/* 0.16.14: the app asks the daemon to read what the sandbox hides from it (the USB/external drives).
 * what: "list" (a folder, as fs_list_json), "pkglist" (as pkg_list_json), "pkgmeta" (as pkg_meta_json).
 * Returns the page's JSON (malloc'd, free it) or NULL when there is no daemon or no answer in wait_ms. */
char *dl_ask_daemon(const char *what, const char *path, int wait_ms);
/* daemon side: fills out with the JSON for what/path; returns 0 when it cannot answer */
void dl_set_ask_handler(int (*fn)(const char *what, const char *path, jb_t *out));
/* del (0.0.109): the daemon deletes the PKG once the installed copy matches it (src/pkgdel.h) */
int dl_relay_install(const char *path, int del, char *err, size_t errn);
/* 0.16.43, the update notice: hands the install of a new version of this app to the daemon, as
 * {"cmd":"selfupdate",...}. The daemon waits for the app (pid) to close, checks the file's SHA-256 and title id,
 * uninstalls the old version and installs the new one. Returns 1, or 0 with err set. */
int dl_relay_selfupdate(const char *path, const char *title, const char *version, const char *sha, int pid, char *err, size_t errn);
/* Daemon side: what applies a relayed {"cmd":"selfupdate",...} (pkg_selfupdate_apply_json) */
void dl_set_selfupdate_handler(int (*fn)(const char *json));

/* Daemon side: what applies a relayed {"cmd":"install",...} (the daemon passes pkg_install_apply_json).
 * Without a handler such a command is only logged and dropped. */
void dl_set_install_handler(int (*fn)(const char *json));


/* Passive side only (0.15.62): cancels the file job the daemon is running (an extraction), as
 * {"cmd":"job_cancel"} -- the app's own fs_job_cancel() only touches a job running in the app. Returns
 * 1 when relayed, 0 when no daemon owns the queue. */
int dl_relay_job_cancel(void);

/* "downloads":[...] for /api/state. */
void dl_state_json(jb_t *b);

/* 1 while a download runs or waits in the queue. */
int dl_is_active(void);

/* 1 when a queued or running download writes inside path (or at it). */
int dl_busy_path(const char *path);

/* The same, counting paused downloads too: an archive whose other parts are paused waits for them */
int dl_waiting_path(const char *path);
/* 0.16.58: 1 while a download that is still going (running or queued) has needle in its name or link, case aside (or,
 * for a .pkg, in the title id of its head): the smart install queue waits for a game that is still downloading.
 * 0.16.59: 2 when the only such downloads are paused or failed (and still in the list; a DLC's own is not counted) */
int dl_pending_name(const char *needle);
/* 0.16.59: 1 while a download marked "extract and install" that is not a .pkg is still going: what it holds is not known
 * until it is extracted, so an update or DLC waits for it too */
int dl_pending_auto_archive(void);

/* 1 when a download other than except has a file with this name and size. */
int dl_has_file(const char *name, long long size, int except);

/* What the console's screen shows: up to max downloads, the running ones first. Returns how many were
 * written; *total is how many exist, *active how many run, *speed their total bytes per second. */
typedef struct {
    char name[256];
    int state; /* 0 running, 1 queued, 2 paused, 3 failed, 4 done */
    long long size, done;
    double speed;
    long long eta; /* seconds left, -1 unknown */
    char err[192];
} dl_view_t;
/* total: the downloads not finished yet (running, queued, paused, failed); the rows still list the finished ones last */
int dl_screen_view(dl_view_t *out, int max, int *total, int *active, double *speed);

#endif /* DL_H */
