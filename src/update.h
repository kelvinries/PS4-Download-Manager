#ifndef UPDATE_H
#define UPDATE_H

/* The update notice (0.16.43). Where releases are published is set once, at build time (PSDM_UPDATE_REPO in
 * version.h, "owner/repo" on GitHub); the app looks at that repository's latest release:
 *   1. check: GET https://api.github.com/repos/<owner>/<repo>/releases/latest, compare its tag with PSDM_VERSION;
 *      a newer one gives a PS4 notification (once per version) and a card on the page;
 *   2. download (the user said yes on the page): the release's .pkg goes to /data/pkg through the download queue,
 *      then the app checks its SHA-256 (GitHub's own digest of the asset, or the .sha256 file next to it);
 *   3. install (the user said yes again): handed to the daemon as {"cmd":"selfupdate"}, and the app closes. The
 *      daemon waits for it to be gone, checks the file again, uninstalls the old version and installs the new one
 *      (a full pkg with the same CONTENT_ID cannot go over the installed one -- daemon/README.md item 81).
 * Nothing of the user's is lost: settings, queue and history are in /data/ps4dm, outside the app.
 *
 * Testing without GitHub: a file state_dir/update_source.txt with one URL (a JSON in the same shape as GitHub's
 * answer, e.g. served from a PC) is used instead -- see docs/ATUALIZACOES.md. */

#include "json.h"

#include <stddef.h>

typedef struct {
    char tag[32];       /* "v0.16.43" as published */
    char version[24];   /* "0.16.43" */
    char notes[16384];  /* the release's text, cut (0.16.59: it was 6144, and the testers' notes lost their English) */
    char pkg_url[1024]; /* browser_download_url of the .pkg */
    char pkg_name[128];
    long long pkg_size;
    char sha[65];        /* lower-case hex, "" when the answer did not carry it */
    char sha_url[1024];  /* the .sha256 asset, when there is one */
} upd_release_t;

/* Starts the checking thread (first look ~5 s after the start, once more 20 s later if it failed, then every 6 h). pkg_dir is where the new pkg is
 * downloaded (/data/pkg on the console). */
void upd_init(const char *state_dir, const char *pkg_dir);
void upd_stop(void);

/* "update":{...} for /api/state */
void upd_json(jb_t *b);

/* Asks for a check now (the page's button). */
void upd_check_now(void);

/* The user said yes: downloads the new pkg. Returns 1, or 0 with err set. */
int upd_download(char *err, size_t errn);

/* The user said yes to installing: hands it to the daemon; the app then closes (upd_exit_requested). */
int upd_install(char *err, size_t errn);

/* For the TV's update card (0.16.50): 0 nothing to show, 1 a newer version, 2 downloading it, 3 downloaded and
 * checked, 4 installing, 5 an error while a newer version is known, 6 preparing (its file is being read and checked). ver gets that version, err the error, file the
 * pkg's file name (to find its download's progress). */
/* The release's text (markdown), for the TV card */
void upd_notes_view(char *out, size_t n);

int upd_screen_view(char *ver, size_t vn, char *err, size_t en, char *file, size_t fn);
/* 1 once the app should close for the daemon to install the new version */
int upd_exit_requested(void);

/* --- pure helpers, tested on the PC --- */

/* <0, 0, >0 like strcmp, for "0.16.9" < "0.16.10"; a leading v is skipped. Unreadable ones compare as 0.0.0. */
int upd_version_cmp(const char *a, const char *b);

/* 0.16.59: the part of a release's notes in lang ("pt", "en", "tr"). A "## " title with a flag starts a language: "## 🇺🇸
 * English"; before the first flag the notes are in Portuguese. No part in lang: the English one; neither: all of it.
 * The page does the same (notesFor in web/index.html). */
void upd_notes_pick(const char *md, const char *lang, char *out, size_t n);

/* Reads a GitHub "release" object. Returns 1 when it has a tag and a .pkg asset. */
int upd_parse_release(const char *json, upd_release_t *r);
/* The newest "teste-v..." pre-release with a .pkg in a GitHub list of releases (the test app). */
int upd_parse_test_release(const char *json, upd_release_t *r);

/* The first 64-hex-digit word of a .sha256 file ("<hex>  name"), lower-cased into out[65]. Returns 1 if found. */
int upd_parse_sha_file(const char *text, char *out);

/* SHA-256 of a file as hex; 1 when read */
int upd_file_sha256(const char *path, char *hex65);

#endif /* UPDATE_H */
