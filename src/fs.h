#ifndef FS_H
#define FS_H

#include "json.h"

#include <stddef.h>

#define FS_PATH_MAX 1024

/* Replaces the allowed roots (host tests). The PS5 uses /data, /mnt/usb0-7 and /mnt/ext0-1. */
void fs_set_roots(const char *const *roots, int n);

/* Tells the file manager which paths a running download writes in; such paths are not moved,
 * renamed or deleted. */
void fs_set_busy_check(int (*busy)(const char *path));

/* Tells who to call when something is moved or renamed (to) or deleted (to is NULL). */
void fs_set_changed(void (*changed)(const char *from, const char *to));

/* Resolves an existing path into out. Returns 1 only if it is inside a mounted root. */
int fs_resolve(const char *path, char *out, size_t n);

/* Resolves a path that may not exist yet: its folder must exist inside a root and its name must be
 * valid. Returns 1 on success. */
int fs_resolve_new(const char *path, char *out, size_t n);

/* 1 when the resolved path is one of the roots. */
int fs_is_root(const char *resolved);

/* Free bytes on the drive holding path, or -1. */
long long fs_free_bytes(const char *path);
/* The app's update (0.16.63): bytes missing for `copies` more copies of a pkg plus a margin, with free_b free; 0 when it
 * fits or when one of the numbers is unknown. copies: 2 before the download (the file, then the installed app), 1 before
 * the install. What the old version gives back is not counted. */
long long fs_update_short(long long pkg, int copies, long long free_b);
/* Free bytes of "/data" in the daemon's space.json text; -1 when it is not there */
long long fs_space_json_free(const char *json);
/* Tests (the throwaway app only, and PC builds): a file with the free MB to pretend; -1 without it */
long long fs_test_free(const char *dir, const char *name);

/* 1 when name is usable as a file name on every drive (exFAT rules). */
int fs_name_ok(const char *name);

/* Copies name with the characters exFAT refuses replaced by '_'. */
void fs_clean_name(const char *name, char *out, size_t n);

/* {"roots":[{path,free,total}]} of the mounted roots. */
void fs_roots_json(jb_t *b);

/* Fills out[] with the paths of the currently mounted roots; returns how many (<= max). */
int fs_mounted_roots(char out[][FS_PATH_MAX], int max);

/* {"path","parent","entries":[{name,dir,size,mtime}]} for a folder. Returns 0 with err set on failure. */
int fs_list_json(const char *path, jb_t *b, char *err, size_t errn);

/* Creates a folder. Returns 0 with err set on failure. */
int fs_mkdir(const char *path, char *err, size_t errn);

/* Renames path to name in the same folder. Returns 0 with err set on failure. */
int fs_rename(const char *path, const char *name, char *err, size_t errn);

/* Starts a job copying (move = 0) or moving paths into the folder to. Returns 0 with err set. */
int fs_paste(int move, const char *const *paths, int n, const char *to, char *err, size_t errn);

/* Starts a job deleting paths, folders with what is inside. Returns 0 with err set. */
int fs_delete(const char *const *paths, int n, char *err, size_t errn);

/* Asks the running job to stop. A cancelled copy removes what it wrote. */
void fs_job_cancel(void);
/* Daemon side, for a copy/move/delete a passive app relayed (0.16.13): the next job carries `tag`, so the
 * app's page can tell its result from an older job's; fs_job_refused records a refusal (bad path, a
 * download using it...) as a failed job with that tag, so the page shows the reason instead of waiting. */
void fs_job_next_tag(long long tag);
/* now_ms() when the last job finished (or was refused), 0 while one runs or before any: the daemon publishes
 * fsjob.json whenever this changes, so a job too quick to be seen running still reaches the page (0.16.17) */
long long fs_job_ended_at(void);
void fs_job_refused(const char *op, long long tag, const char *path, const char *error);

/* "job":{...} or "job":null, for /api/state. */
void fs_job_json(jb_t *b);

/* Daemon side: write the current job object to `path` (for a passive app to read and show progress). */
void fs_job_write_file(const char *path);
void fs_space_write_file(const char *path); /* daemon (unsandboxed) writes drive sizes for the app */

/* The job for the console's screen: 0 when there is none. op is copy, move, delete or extract; state 0
 * running, 1 done, 2 failed, 3 cancelled. */
int fs_job_view(char *op, size_t opn, int *state, char *cur, size_t curn, long long *done, long long *total, long long *eta);

/* 1 while a job runs. */
int fs_job_running(void);

/* ---- for the extraction job (extract.c) ---- */

/* Reserves the job for an extraction of path into to. Returns 0 with err set when one is running. */
int fs_job_begin(const char *path, const char *to, char *err, size_t errn);
/* Runs fn as the reserved job; it returns 1 on success. */
int fs_job_launch(int (*fn)(void), char *err, size_t errn);
/* From the job: its total, what was done, what it is on, whether to stop, and why it failed. */
int fs_job_recent(void); /* running, or finished less than 30 s ago */
void fs_job_total(long long total);
void fs_job_add(long long n);
void fs_job_current(const char *path);
int fs_job_cancelled(void);
void fs_job_error(const char *code, const char *msg);
void fs_job_failure(char *code, size_t coden, char *msg, size_t msgn);

/* 1 when a download is writing path or the PS5 is installing from it. */
int fs_path_busy(const char *path);

/* 1 when path is on a FAT32 drive. */
int fs_is_fat32(const char *path);
int fs_boot_is_fat32(const unsigned char *sector); /* 512 bytes: 1 FAT32, 0 another, -1 not known */

/* 1 when path is on a USB/external drive that is not connected now */
int fs_drive_missing(const char *path);

/* A name for base that is free in dir. */
void fs_free_name(const char *dir, const char *base, char *out, size_t n);

/* Deletes a folder and what is inside. */
void fs_remove_tree(const char *path);

/* Deleting moves to <drive>/.ps4dm-trash instead (on/off), and fs_trash_purge removes in the background what has been
 * there for more than a week. Off by default here; the app turns it on from its settings. */
void fs_set_trash(int on);

/* Free and total bytes of the first drive whose size the console tells (0, 0 when none does). */
void fs_main_space(long long *freeb, long long *total);
void fs_refresh_space(void); /* asks the console (slow, maybe): never from the screen's thread */
void fs_trash_purge(void);

/* Tells that path was moved or deleted (to is NULL). */
void fs_tell_changed(const char *from, const char *to);

/* Waits for a running job to stop (cancelling it). */
void fs_stop(void);

#endif /* FS_H */
