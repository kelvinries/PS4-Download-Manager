#ifndef PKGDEL_H
#define PKGDEL_H

#include <stddef.h>

/* 0.0.109: "delete the PKG after installing". The PS4 keeps a byte-for-byte copy of an installed PKG (a game's app.pkg, an
 * update's patch.pkg, a DLC's ac.pkg), so the file is only deleted once that copy is there and matches it: the same size
 * and the same bytes at the start, at the end and at 64 places in between. In any doubt the file stays.
 * That finds another package or an unfinished copy; it is not a full comparison (25 GB would hold the queue for minutes).
 *
 * Returns 1 when the installed copy matches, 0 when not (why says it). root goes before the console's paths: "" on the
 * PS4, a folder in the tests. */
int pkgdel_installed(const char *root, const char *pkg, char *why, size_t n);

/* pkgdel_installed, asked again every second up to tries times (the copy can show up a moment after the PS4's last
 * report), then deletes the PKG. Returns 1 deleted, 0 kept. */
int pkgdel_after_install(const char *root, const char *pkg, int tries, char *why, size_t n);

#endif /* PKGDEL_H */
