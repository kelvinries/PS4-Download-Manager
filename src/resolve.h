#ifndef RESOLVE_H
#define RESOLVE_H

#include "http.h"

#include <stddef.h>
#include <stdint.h>

/* The link of the file itself, for the page links of the sites in SPECS.md. Asks the site for its
 * page when that is the only way. Returns 0 for any other link, and when the page has no file. */
int resolve_link(const char *url, int insecure, const http_opts_t *opts, char *out, size_t n);

/* What a site says of the link it gave */
typedef struct {
    int one_shot;     /* the link works for one request only (1fichier's free links): no probe before the download */
    char name[256];   /* the file's name from the site's page, "" when not known */
    int aes_ctr;      /* the file comes ciphered (MEGA): deciphered with AES-128-CTR, key and nonce, as it is written */
    int pass;         /* the site asks for the file's password: 1 none was given, 2 the one given is wrong */
    uint8_t key[16], nonce[8];
    char why[192];    /* 0.16.54: a known site whose page did not give the file: why, for the page ("" when not known) */
} resolve_info_t;

/* resolve_link, also filling ri (may be NULL). */
int resolve_link_info(const char *url, int insecure, const http_opts_t *opts, char *out, size_t n, resolve_info_t *ri);

/* The same, without asking the site: for links that only need to be written another way. */
int resolve_rewrite(const char *url, char *out, size_t n);

/* The download button's link in a MediaFire page. Returns 1 if it is there. */
int resolve_mediafire_page(const char *html, char *out, size_t n);

/* The link of a file that a web page holds in its text: a link (plain, or with the slashes escaped as in JSON) whose
 * name ends like a file (.pkg, .zip, .rar, .7z ...). The first one. Returns 1 if there is one. */
int resolve_scan_page(const char *html, char *out, size_t n);

/* Reads the page that url leads to and takes the file's link from it (resolve_scan_page). Returns 1 if found. */
int resolve_from_page(const char *url, int insecure, const http_opts_t *opts, char *out, size_t n, int *pass_need);

/* Rootz: the pageToken a /d/<id> page holds. Returns 1 if it is there. */
int resolve_rootz_token(const char *html, char *out, size_t n);

/* Rootz: reads the answer of /api/files/download-by-short. Returns 1 with out set to
 * https://host/api/files/proxy-download/<fileId> and *wait_s to the seconds the site asks to wait;
 * 0 with why set (a password, not allowed, an error). */
int resolve_rootz_answer(const char *json, const char *host, char *out, size_t n, int *wait_s, char *why, size_t whyn);

/* AkiraBox: the file id of a path /<id>/file. Returns 1 if path is one. */
int resolve_akirabox_id(const char *path, char *out, size_t n);

/* AkiraBox: reads the answer of POST /api/files/<id>/download. Returns 1 with out set to the file's https link;
 * 0 with why set (a captcha, the site's error). */
int resolve_akirabox_answer(const char *json, char *out, size_t n, char *why, size_t whyn);

/* 1fichier: the seconds its page counts down (var ct = N), 60 when it does not say. */
int resolve_1fichier_counter(const char *html);

/* 1fichier: reads the page its form answers. Returns 1 with out set to the https://a-N.1fichier.com/ link;
 * 0 with why set, and *wait_min when it asks to wait between free downloads. */
int resolve_1fichier_answer(const char *html, char *out, size_t n, int *wait_min, char *why, size_t whyn);

/* 1fichier: https://1fichier.com/?<id> from a path /?<id>..., anything after the id left out. Returns 0 for another path. */
int resolve_1fichier_url(const char *path, char *out, size_t n);

/* 1fichier: the file's name its page shows (tier-name), HTML entities undone. Returns 1 if there is one. */
int resolve_1fichier_name(const char *html, char *out, size_t n);

/* MEGA: the file id and the 32-byte key of a link mega.nz/file/<id>#<key> (or the old #!<id>!<key>). Returns 1 if it is one. */
int resolve_mega_link(const char *url, char *id, size_t idn, uint8_t key[32]);

/* MEGA: from the file's 32-byte key, the AES key (its halves xored) and the CTR nonce. */
void resolve_mega_key(const uint8_t key[32], uint8_t aes_key[16], uint8_t nonce[8]);

/* MEGA: the name in its ciphered attributes (base64url "at"), with the AES key. Returns 1 if they decipher. */
int resolve_mega_name(const char *at, const uint8_t aes_key[16], char *out, size_t n);

/* MEGA: reads the answer to {"a":"g"}: 1 with the download link in out and *size set; 0 with why set. at gets the attributes. */
int resolve_mega_answer(const char *json, char *out, size_t n, long long *size, char *at, size_t atn, char *why, size_t whyn);

/* Google Drive's virus-scan warning page: the link its download button sends. Returns 1 if the page is one. */
int resolve_drive_form(const char *html, char *out, size_t n);

/* FileKeeper: what its countdown element says about the free download */
typedef struct {
    char code[32], rand[128], referer[512], method[64];
    int countdown, password, captcha;
} resolve_fk_t;

/* Reads FileKeeper's /download page. Returns 1 when it has the countdown element. */
int resolve_filekeeper_page(const char *html, resolve_fk_t *fk);

/* XFileSharing (the script of many file hosts): what the download form needs */
typedef struct {
    int wait, captcha, password;
    char fname[256];
    const char *page;   /* in: the page's address, for an empty referer field */
} resolve_xfs_t;

/* What a site's error message is about */
enum { XFS_NONE, XFS_GONE, XFS_LATER, XFS_PREMIUM, XFS_PLACE, XFS_AGAIN, XFS_WAIT, XFS_OTHER };

/* Classifies an XFileSharing error message; *wait_s gets the seconds of a "wait N minutes" (-1 when none). */
int resolve_xfs_problem(const char *msg, int *wait_s);

/* Seconds in "1 hour, 5 minutes, 20 seconds"; -1 when there are none. */
int resolve_xfs_seconds(const char *text);

/* The download1/download2 form of an XFileSharing page: its action and its fields as a form body (the free button,
 * pass as the password when it asks). Returns 1 or 2 (which form), 0 when the page has none. */
int resolve_xfs_form(const char *html, const char *pass, char *action, size_t an, char *body, size_t bn, resolve_xfs_t *xi);

/* The page's countdown in seconds (0 when none), at most 90. */
int resolve_xfs_wait(const char *html);

/* The file's link on the page after download2. */
int resolve_xfs_link(const char *html, const char *fname, char *out, size_t n);

#endif /* RESOLVE_H */
