/* PS4 Download Manager: the "Install PKG" page -- find .pkg files on the console's drives, read each
 * one's param.sfo for a human name/title id/version/type, and let the user install one (handed to the
 * daemon, the only side that can -- see pkg_probe.c and daemon/README.md item 11), open its folder or
 * delete it.
 *
 * The install itself is NOT done here: on a real PS4 Pro (GoldHEN, FW 13.04) the in-app installer (Bgft
 * via libSceAppInstUtil) always refused with 0x80990050, because the app can never raise its authid on
 * PS4 (its elevate code is PS5-only). The working path is the daemon: it elevates to ShellCore and
 * drives BGFT (sceBgftServiceIntDownloadRegisterTaskByStorageEx). So this file is just the finder/UI
 * side; pressing Install relays {"cmd":"install","path"} to the daemon through the inbox. The old
 * standalone-installer notes are kept in git history / daemon/README.md for whoever needs them. */

#include "pkg.h"

#include "fs.h"
#include "json.h"
#include "log.h"
#include "util.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

void pkg_preload(void) { }

/* <state>/icons: each PKG's icon0.png, taken out once while the drives are searched (0.16.26) */
static char g_icon_dir[FS_PATH_MAX];

int pkg_init(const char *state_dir)
{
    if (state_dir && state_dir[0]) {
        snprintf(g_icon_dir, sizeof(g_icon_dir), "%s/icons", state_dir);
        mkdir(g_icon_dir, 0777);
        chmod(g_icon_dir, 0777); /* the daemon writes them, the app reads them */
    }
    return 1;
}

const char *pkg_icon_dir(void)
{
    return g_icon_dir;
}

void pkg_stop(void) { }

int pkg_is_active(void) { return 0; }

int pkg_busy_path(const char *path)
{
    (void)path;
    return 0;
}

void pkg_path_changed(const char *from, const char *to)
{
    (void)from;
    (void)to;
}

/* ---- reading a PKG's param.sfo (its display name, title id, version, category) ---- */

#define PKG_MAGIC 0x7F434E54u /* "\x7FCNT", big-endian in the header */
#define SFO_MAGIC 0x46535000u /* "\0PSF", read as a little-endian u32 */

static uint32_t be32(const unsigned char *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}
static uint32_t le32(const unsigned char *p)
{
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
}
static uint16_t le16(const unsigned char *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

/* Copies a null-terminated SFO string value, at most len bytes, dropping control characters. */
static void sfo_copy(char *out, size_t n, const char *val, uint32_t len)
{
    size_t i = 0;
    for (; i < len && i + 1 < n && val[i]; i++) out[i] = (unsigned char)val[i] >= 0x20 ? val[i] : ' ';
    out[i] = 0;
}

/* Reads path's param.sfo. Fills the fields it finds (any may stay ""). Returns 1 for a valid PKG
 * (CNT magic present), 0 otherwise. Only the header, the entry table and the (small) param.sfo region
 * are read, so this is quick even for a multi-GB package. */
int pkg_read_meta(const char *path, char *title, size_t titn, char *titleid, size_t tidn, char *version,
                         size_t vern, char *category, size_t catn, long long *size)
{
    title[0] = titleid[0] = version[0] = category[0] = 0;
    *size = 0;
    struct stat st;
    if (stat(path, &st) == 0) *size = (long long)st.st_size;

    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    /* stat's st_size is unreliable in the app sandbox (wrong struct layout, same class of bug as statfs:
     * seen 09/12 -- a 660 MB pkg reported as 1.29 MB, others as 0). The real size is where the end of the
     * file we just opened is. long is 64-bit on the PS4 (LP64), so files over 2 GB are fine. */
    if (fseek(f, 0, SEEK_END) == 0) {
        long end = ftell(f);
        if (end > 0) *size = (long long)end;
        fseek(f, 0, SEEK_SET);
    }
    unsigned char hdr[0x20];
    if (fread(hdr, 1, sizeof(hdr), f) != sizeof(hdr) || be32(hdr) != PKG_MAGIC) {
        fclose(f);
        return 0;
    }
    uint32_t ent_cnt = be32(hdr + 0x10);
    uint32_t tbl_off = be32(hdr + 0x18);
    if (ent_cnt > 8192) ent_cnt = 8192; /* sanity cap */

    uint32_t sfo_off = 0, sfo_size = 0;
    for (uint32_t i = 0; i < ent_cnt; i++) {
        unsigned char e[0x20];
        if (fseek(f, (long)tbl_off + (long)i * 0x20, SEEK_SET) != 0) break;
        if (fread(e, 1, sizeof(e), f) != sizeof(e)) break;
        if (be32(e) == 0x1000) { /* param.sfo entry id */
            sfo_off = be32(e + 0x10);
            sfo_size = be32(e + 0x14);
            break;
        }
    }

    if (sfo_off && sfo_size && sfo_size <= 0x10000) {
        unsigned char *s = malloc(sfo_size);
        if (s && fseek(f, (long)sfo_off, SEEK_SET) == 0 && fread(s, 1, sfo_size, f) == sfo_size &&
            le32(s) == SFO_MAGIC) {
            uint32_t ktbl = le32(s + 0x08), dtbl = le32(s + 0x0C), nent = le32(s + 0x10);
            if (nent > 1024) nent = 1024;
            for (uint32_t i = 0; i < nent; i++) {
                uint32_t ie = 0x14 + i * 0x10;
                if (ie + 0x10 > sfo_size) break;
                uint16_t koff = le16(s + ie);
                uint32_t vlen = le32(s + ie + 4);
                uint32_t doff = le32(s + ie + 0x0C);
                if ((uint32_t)ktbl + koff >= sfo_size || (uint32_t)dtbl + doff >= sfo_size) continue;
                char key[32];
                sfo_copy(key, sizeof(key), (const char *)(s + ktbl + koff), sfo_size - (ktbl + koff));
                const char *val = (const char *)(s + dtbl + doff);
                uint32_t avail = sfo_size - (dtbl + doff);
                if (vlen > avail) vlen = avail;
                if (!strcmp(key, "TITLE")) sfo_copy(title, titn, val, vlen);
                else if (!strcmp(key, "TITLE_ID")) sfo_copy(titleid, tidn, val, vlen);
                else if (!strcmp(key, "CATEGORY")) sfo_copy(category, catn, val, vlen);
                else if (!strcmp(key, "APP_VER")) sfo_copy(version, vern, val, vlen);
                else if (!strcmp(key, "VERSION") && !version[0]) sfo_copy(version, vern, val, vlen);
            }
        }
        free(s);
    }
    fclose(f);
    return 1;
}

/* ---- the PKG's icon (icon0.png, entry id 0x1200), cached in <state>/icons ---- */

#define PKG_ICON_MAX (1024 * 1024)

/* The cache name: a hash of the path and the size, so a replaced file gets a new icon */
static void icon_name(const char *path, long long size, char *out, size_t n)
{
    uint64_t h = 1469598103934665603ULL;
    for (const unsigned char *p = (const unsigned char *)path; *p; p++) h = (h ^ *p) * 1099511628211ULL;
    for (int i = 0; i < 8; i++) h = (h ^ (unsigned char)(size >> (i * 8))) * 1099511628211ULL;
    snprintf(out, n, "%016llx.png", (unsigned long long)h);
}

/* Makes sure the icon of path is in the cache; puts its file name in out ("" when the PKG has none, or
 * it is encrypted, or there is no cache). Reads at most the entry table and the icon itself. */
static void pkg_icon_cached(const char *path, long long size, char *out, size_t n)
{
    out[0] = 0;
    if (!g_icon_dir[0]) return;
    char name[40], full[FS_PATH_MAX + 48];
    icon_name(path, size, name, sizeof(name));
    snprintf(full, sizeof(full), "%s/%s", g_icon_dir, name);
    long long isz = file_size_of(full); /* not stat's st_size: wrong in the app (see pkg_read_meta) */
    if (isz >= 0) {
        if (isz > 0) snprintf(out, n, "%s", name);
        return; /* an empty file: this PKG has no usable icon, asked before */
    }
    FILE *f = fopen(path, "rb");
    if (!f) return;
    unsigned char hdr[0x20], *png = NULL;
    uint32_t off = 0, len = 0;
    if (fread(hdr, 1, sizeof(hdr), f) == sizeof(hdr) && be32(hdr) == PKG_MAGIC) {
        uint32_t ent_cnt = be32(hdr + 0x10), tbl_off = be32(hdr + 0x18);
        if (ent_cnt > 8192) ent_cnt = 8192;
        for (uint32_t i = 0; i < ent_cnt; i++) {
            unsigned char e[0x20];
            if (fseek(f, (long)tbl_off + (long)i * 0x20, SEEK_SET) != 0 || fread(e, 1, sizeof(e), f) != sizeof(e)) break;
            if (be32(e) == 0x1200) { /* icon0.png */
                off = be32(e + 0x10);
                len = be32(e + 0x14);
                break;
            }
        }
    }
    static const unsigned char sig[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n' };
    if (off && len >= 8 && len <= PKG_ICON_MAX && (png = malloc(len)) != NULL && fseek(f, (long)off, SEEK_SET) == 0 &&
        fread(png, 1, len, f) == len && !memcmp(png, sig, 8)) {
        char tmp[FS_PATH_MAX + 56];
        snprintf(tmp, sizeof(tmp), "%s.tmp", full);
        FILE *o = fopen(tmp, "wb");
        int ok = o && fwrite(png, 1, len, o) == len;
        if (o && fclose(o) != 0) ok = 0;
        if (ok && rename(tmp, full) == 0) {
            chmod(full, 0666);
            snprintf(out, n, "%s", name);
        } else unlink(tmp);
    } else {
        FILE *o = fopen(full, "wb"); /* remember "no icon" (an encrypted entry is not a PNG) */
        if (o) fclose(o);
    }
    free(png);
    fclose(f);
}

/* ---- scanning the drives for .pkg files ---- */

#define PKG_MAX 256        /* most pkgs listed */
#define PKG_MAX_DEPTH 6    /* pkgs live shallow (/data/pkg, /data/homebrew/X, a USB folder) */
#define PKG_MAX_DIRS 4000  /* most folders opened */
#define PKG_MAX_OPS 400000 /* most directory entries looked at */
#define PKG_QCAP 8192      /* most folders queued at once */

static int ends_pkg(const char *name)
{
    size_t n = strlen(name);
    return n > 4 && !strcasecmp(name + n - 4, ".pkg");
}

/* One `{...}` object for a pkg: path, a human name, title id, version, category, size, free space on
 * its drive. `fallback` is the name to show when the pkg has no readable param.sfo (its file name). */
/* Free space of the drive a file is on, asked about its folder: the console's sandbox refuses statfs on a file
 * path (EPERM; user report 13, 20/12: 109 "statfs failed" lines, one per pkg). */
static long long folder_free(const char *path)
{
    char dir[FS_PATH_MAX];
    snprintf(dir, sizeof(dir), "%s", path);
    char *sl = strrchr(dir, '/');
    if (sl && sl != dir) *sl = 0;
    else snprintf(dir, sizeof(dir), "/");
    return fs_free_bytes(dir);
}

static void emit_pkg_obj(jb_t *b, const char *path, const char *fallback, long long free_b)
{
    char title[128], tid[24], ver[24], cat[16];
    long long sz = 0;
    if (!pkg_read_meta(path, title, sizeof(title), tid, sizeof(tid), ver, sizeof(ver), cat, sizeof(cat), &sz)) {
        sz = file_size_of(path); /* not a valid pkg: still list it, by file name and file size */
        if (sz < 0) sz = 0;
        title[0] = 0;
    }
    jb_printf(b, "{\"path\":");
    jb_str(b, path);
    jb_printf(b, ",\"name\":");
    jb_str(b, title[0] ? title : fallback);
    jb_printf(b, ",\"titleid\":");
    jb_str(b, tid);
    jb_printf(b, ",\"version\":");
    jb_str(b, ver);
    jb_printf(b, ",\"category\":");
    jb_str(b, cat);
    char icon[40] = "";
    if (title[0]) pkg_icon_cached(path, sz, icon, sizeof(icon));
    jb_printf(b, ",\"icon\":");
    jb_str(b, icon);
    jb_printf(b, ",\"size\":%lld,\"free\":%lld}", sz, free_b);
}

/* Metadata for a single pkg the user picked by hand ("choose another file"). */
void pkg_meta_json(const char *path, jb_t *b)
{
    struct stat st;
    if (!path || !path[0] || stat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        jb_printf(b, "{\"error\":\"pkg not found\"}");
        return;
    }
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    jb_printf(b, "{\"pkg\":");
    emit_pkg_obj(b, path, base, folder_free(path));
    jb_printf(b, "}");
}

/* Breadth-first on purpose: a plain depth-first walk can sink into one huge game-data subtree and burn
 * the whole budget before it ever reaches /data/pkg. BFS visits every shallow folder (where pkgs
 * actually are) first, so the common locations are always covered. */
void pkg_list_json(jb_t *b)
{
    char roots[16][FS_PATH_MAX];
    int nr = fs_mounted_roots(roots, 16);
    jb_printf(b, "{\"pkgs\":[");

    struct qitem {
        char *path;
        int depth;
    };
    struct qitem *q = malloc(sizeof(*q) * PKG_QCAP);
    /* 0.16.56: folders already queued, by device and inode. A link back to a folder already seen is not walked
     * again: user report 13 (20/12) listed every pkg twice, once more through WinePS4's
     * prefix/dosdevices/z: (a link to the whole file system). An inode of 0 (unknown) is never matched. */
    struct seen_dir { dev_t dev; ino_t ino; };
    struct seen_dir *seen = calloc(PKG_QCAP, sizeof(*seen));
    int nseen = 0;
    int count = 0, first = 1, dirs = 0;
    long ops = 0;
    if (q) {
        int head = 0, tail = 0;
        for (int i = 0; i < nr && tail < PKG_QCAP; i++) {
            struct stat rst;
            if (seen && stat(roots[i], &rst) == 0 && rst.st_ino != 0 && nseen < PKG_QCAP) {
                int dup = 0;
                for (int k = 0; k < nseen && !dup; k++) dup = seen[k].ino == rst.st_ino && seen[k].dev == rst.st_dev;
                if (dup) continue;
                seen[nseen].dev = rst.st_dev; seen[nseen].ino = rst.st_ino; nseen++;
            }
            q[tail].path = strdup(roots[i]);
            q[tail].depth = 0;
            if (q[tail].path) tail++;
        }
        while (head < tail && count < PKG_MAX && dirs < PKG_MAX_DIRS && ops < PKG_MAX_OPS) {
            char *dir = q[head].path;
            int depth = q[head].depth;
            head++;
            dirs++;
            DIR *dp = opendir(dir);
            long long dir_free = -2; /* asked once per folder, when it has a pkg */
            if (dp) {
                struct dirent *e;
                while ((e = readdir(dp)) != NULL && count < PKG_MAX && ops < PKG_MAX_OPS) {
                    ops++;
                    if (e->d_name[0] == '.') continue; /* "." ".." and hidden */
                    char p[FS_PATH_MAX];
                    if (snprintf(p, sizeof(p), "%s/%s", dir, e->d_name) >= (int)sizeof(p)) continue;
                    struct stat st;
                    /* stat, not lstat: on the console the subfolders of /data show up as symlinks, so
                     * lstat reported them as links (not dirs) and the scan never descended into
                     * /data/pkg (seen 09/12: "1 folders, 0 pkgs"). The depth and folder caps bound any
                     * symlink loop. fs_list_json uses stat for the same reason. */
                    if (stat(p, &st) != 0) continue;
                    if (S_ISDIR(st.st_mode)) {
                        if (!strcmp(e->d_name, "dosdevices")) continue; /* Wine's drive letters: links to drives */
                        if (seen && st.st_ino != 0) {
                            int dup = 0;
                            for (int k = 0; k < nseen && !dup; k++) dup = seen[k].ino == st.st_ino && seen[k].dev == st.st_dev;
                            if (dup) continue;
                            if (nseen < PKG_QCAP) { seen[nseen].dev = st.st_dev; seen[nseen].ino = st.st_ino; nseen++; }
                        }
                        if (depth + 1 <= PKG_MAX_DEPTH && tail < PKG_QCAP) {
                            q[tail].path = strdup(p);
                            q[tail].depth = depth + 1;
                            if (q[tail].path) tail++;
                        }
                    } else if (S_ISREG(st.st_mode) && ends_pkg(e->d_name)) {
                        if (!first) jb_printf(b, ",");
                        if (dir_free == -2) dir_free = fs_free_bytes(dir);
                        emit_pkg_obj(b, p, e->d_name, dir_free);
                        first = 0;
                        count++;
                    }
                }
                closedir(dp);
            }
            free(dir);
        }
        while (head < tail) free(q[head++].path); /* free whatever is still queued */
        free(q);
    }
    free(seen);
    log_line("pkg: scan done -- %d roots, %d folders, %ld entries, %d pkg(s) found", nr, dirs, ops, count);
    jb_printf(b, "],\"capped\":%s}", count >= PKG_MAX ? "true" : "false");
}
