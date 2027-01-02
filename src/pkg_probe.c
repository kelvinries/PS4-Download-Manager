/* See pkg_probe.h. Diagnostic for the libSceAppInstUtil PKG-install path, run from the daemon.
 *
 * Why the daemon and not the app: the app (OpenOrbis, signed/sandboxed) has no kernel credential
 * swap on PS4 at all -- its elevate code is PS5-only (#ifdef __PROSPERO__ in src/main.c), so on PS4 it
 * could never raise its authid, which the install path needs. The daemon is loaded unsandboxed through
 * GoldHEN with the ps4-payload-dev SDK's kernel helpers, so it is the first place this swap can even be
 * attempted on PS4. See daemon/README.md item 11 for the full investigation and the error codes to
 * expect (0x80990050, 0x80990085 fragmentation, etc.). */
#include "pkg_probe.h"
#include "auto.h"
#include <fcntl.h>
#include "bigmem.h"
#include "json.h"
#include "pkgdel.h"

#include "log.h"
#include "util.h"
#include "version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef PS4DM_DAEMON
#include <dlfcn.h>
#include <errno.h>
#include <sys/mman.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>
#include <time.h>
#include <ps4/authid.h>
#include <ps4/kernel.h>

/* a .pkg path: extracted archives nest folders with long names (a 273-character path was cut at 255 and BGFT
 * refused it with 0x8099006a, 17/12) */
#define PKG_PATH_MAX 1024

#define APPINST_SPRX "/system/common/lib/libSceAppInstUtil.sprx"
#define BGFT_SPRX    "/system/common/lib/libSceBgft.sprx"
#define USERSVC_SPRX "/system/common/lib/libSceUserService.sprx"
#define SCE_AUTHID_SHELLCORE 0x3800000000000010ULL /* flatz: the install path wants ShellCore's authid */

/* BGFT (background file transfer / install service) local-storage install. sceAppInstUtilAppInstallPkg
 * is ACCEPTED (0x0) but the system never promotes the package in our context (CE-30012-6, seen 09/12,
 * daemon/README.md item 11) -- the install service needs a real BGFT task. These struct layouts are the
 * ABI verified against a shipping PS4 homebrew installer (SSPI) by the GullDW project: the param struct
 * is exactly 104 bytes with packageSize (uint64) at offset 96 -- the OpenOrbis Bgft.h header gets this
 * wrong (declares packageSize as uint32), so we define our own and _Static_assert the layout. */
#pragma pack(push, 8)
struct bgft_dl_param {
    int32_t userId;
    int32_t entitlementType;    /* 5 = local game package on GoldHEN */
    const char *id;             /* "" -- the content id is read from the pkg */
    const char *contentUrl;     /* /user/data/... (the service sees the global VFS, not /data) */
    const char *contentExUrl;   /* NULL */
    const char *contentName;    /* display name */
    const char *iconPath;       /* "" */
    const char *skuId;          /* NULL */
    uint32_t option;            /* 0x10000 = DISABLE_CDN_QUERY_PARAM */
    const char *playgoScenarioId; /* "0" */
    const char *releaseDate;    /* NULL */
    const char *packageType;    /* "" */
    const char *packageSubType; /* "" */
    uint64_t packageSize;       /* offset 96 */
};
#pragma pack(pop)
struct bgft_dl_param_ex {
    struct bgft_dl_param params;
    uint32_t slot;
};
struct bgft_progress { /* 64-byte layout (OpenOrbis header uses 32-bit sizes: wrong) */
    uint32_t bits;
    int32_t errorResult;
    uint64_t length, transferred, lengthTotal, transferredTotal;
    uint32_t numIndex, numTotal, restSec, restSecTotal;
    int32_t preparingPercent, localCopyPercent;
};
struct bgft_init_params {
    void *heap;
    size_t heapSize;
};
_Static_assert(sizeof(struct bgft_dl_param) == 104, "BGFT param ABI mismatch");
_Static_assert(offsetof(struct bgft_dl_param, packageSize) == 96, "packageSize offset mismatch");
_Static_assert(sizeof(struct bgft_dl_param_ex) == 112, "BGFT paramEx ABI mismatch");
_Static_assert(sizeof(struct bgft_progress) == 64, "BGFT progress ABI mismatch");

#define BGFT_HEAP_SIZE (1024u * 1024u)
#define BGFT_ALREADY_INIT 0x80990001u
#define BGFT_OPT_DISABLE_CDN_QUERY_PARAM 0x10000u

typedef int (*fn_init_t)(void);
typedef int (*fn_term_t)(void);
typedef int (*fn_install_t)(const char *path, void *opt);
/* flatz's header: 3 args (path, titleId out, isApp out). 0.15.36/0.15.37 wrongly declared 2, so the
 * 3rd (an int* the function writes to) was whatever garbage was in the register -- the most likely
 * cause of the hang/corruption seen on 09/12. Fixed here. */
typedef int (*fn_titleid_t)(const char *path, char *out_titleid, int *out_is_app);
typedef int (*fn_prepare_t)(const char *path); /* sceAppInstUtilAppPrepareOverwritePkg, for an update */

/* The current step, so the watchdog can name whichever SCE call hung. One probe runs at a time. */
static volatile int g_probe_done;
static volatile int g_install_busy; /* 1 across prepare+install: the daemon must not step down then */
static char g_probe_step[64] = "idle";

int pkg_probe_install_busy(void)
{
    return g_install_busy;
}

/* ---- Real feature: install a PKG on request from the app (inbox {"cmd":"install","path"}). The app
 * is passive and cannot install (no authid, sandboxed); it relays here and the daemon drives BGFT, the
 * same path proven on 09/12. Progress is written to state_dir/install.json for the app to show. ---- */

static char g_pkg_state_dir[200];
static volatile int g_pkg_installing; /* one install at a time */

/* 0.16.50: the installs asked while one runs wait in a queue. They were dropped ("an install is already running"),
 * which went unnoticed while each install "finished" in 2 s; now that an install is followed to its real end, a
 * row of DLCs asked one after the other lost all but the first (17/12). */
#define INSTALL_QUEUE 64
static pthread_mutex_t g_iq_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_iq[INSTALL_QUEUE][PKG_PATH_MAX];
static auto_qkey_t g_iq_key[INSTALL_QUEUE]; /* 0.16.58: what each one is, for the smart order */
static char g_iq_del[INSTALL_QUEUE]; /* 0.0.109: delete the PKG once installed (the page's switch) */
static int g_iq_n;
static int g_del_cur;             /* the running install: delete its PKG when the installed copy matches */
static int g_del_n, g_del_kept_n; /* of this row of installs: PKGs deleted, and kept because the copy was not confirmed */
/* 0.16.58: a row of PKGs picked together reaches us one request at a time; the first waits this long, so the others are
 * in the queue and the game goes before its update and DLCs even when a DLC was asked first */
#define INSTALL_GATHER_S 2

/* Puts path in its place (auto_queue_place: per game, the game, its updates from the oldest, its DLCs). With g_iq_lock. */
static int iq_add_locked(const char *path, int del)
{
    for (int i = 0; i < g_iq_n; i++)
        if (!strcmp(g_iq[i], path)) {
            g_iq_del[i] = (char)del; /* the last answer counts */
            return 0;
        }
    if (g_iq_n >= INSTALL_QUEUE) return -1;
    auto_qkey_t k;
    auto_qkey_of(path, &k);
    int at = auto_queue_place(g_iq_key, g_iq_n, &k);
    memmove(g_iq[at + 1], g_iq[at], sizeof(g_iq[0]) * (size_t)(g_iq_n - at));
    memmove(&g_iq_key[at + 1], &g_iq_key[at], sizeof(g_iq_key[0]) * (size_t)(g_iq_n - at));
    memmove(&g_iq_del[at + 1], &g_iq_del[at], sizeof(g_iq_del[0]) * (size_t)(g_iq_n - at));
    snprintf(g_iq[at], sizeof(g_iq[0]), "%s", path);
    g_iq_del[at] = (char)del;
    g_iq_key[at] = k;
    g_iq_n++;
    if (at < g_iq_n - 1)
        log_line("pkg_probe: %s (%s, %s) goes ahead of %d in the queue: the game first, then updates, then DLCs", path,
                 k.tid[0] ? k.tid : "?", k.rank == 0 ? "game" : k.rank == 1 ? "update" : k.rank == 2 ? "DLC" : "other",
                 g_iq_n - 1 - at);
    return 1;
}

/* Takes the first one off the queue into out (and its "delete after" into g_del_cur); 0 when it is empty. With g_iq_lock. */
static int iq_pop_locked(char *out, size_t n)
{
    if (!g_iq_n) return 0;
    snprintf(out, n, "%s", g_iq[0]);
    g_del_cur = g_iq_del[0];
    memmove(&g_iq_del[0], &g_iq_del[1], sizeof(g_iq_del[0]) * (size_t)(g_iq_n - 1));
    memmove(g_iq[0], g_iq[1], sizeof(g_iq[0]) * (size_t)(g_iq_n - 1));
    memmove(&g_iq_key[0], &g_iq_key[1], sizeof(g_iq_key[0]) * (size_t)(g_iq_n - 1));
    g_iq_n--;
    return 1;
}

void pkg_install_init(const char *state_dir)
{
    if (state_dir) snprintf(g_pkg_state_dir, sizeof(g_pkg_state_dir), "%s", state_dir);
}

/* Atomic-ish: write to a temp file then rename over install.json, so the app never reads a half file.
 * state is "installing" | "done" | "error"; err_code is the SCE code when state is "error". eta (0.0.105): the
 * seconds left of this PKG, -1 when not known. */
static void install_json_write_eta(const char *name, const char *state, int percent, unsigned err_code, long long eta)
{
    if (!g_pkg_state_dir[0]) return;
    char tmp[256], fin[256];
    snprintf(tmp, sizeof(tmp), "%s/install.json.tmp", g_pkg_state_dir);
    snprintf(fin, sizeof(fin), "%s/install.json", g_pkg_state_dir);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fputs("{\"name\":\"", f);
    for (const char *p = name ? name : ""; *p; p++) {
        if (*p == '"' || *p == '\\') fputc('\\', f);
        if ((unsigned char)*p >= 0x20) fputc(*p, f);
    }
    /* queued: how many more installs wait their turn (0.16.51), so the page follows a whole row of PKGs */
    fprintf(f, "\",\"state\":\"%s\",\"percent\":%d,\"error\":%u,\"queued\":%d,\"eta\":%lld,\"deleted\":%d,\"kept\":%d,\"ts\":%lld}\n", state,
            percent, err_code, g_iq_n, eta, g_del_n, g_del_kept_n, (long long)time(NULL));
    fclose(f);
    rename(tmp, fin);
}

static void install_json_write(const char *name, const char *state, int percent, unsigned err_code)
{
    install_json_write_eta(name, state, percent, err_code, -1);
}

/* 0.16.51: a DLC that BGFT calls finished can still have been thrown away by the PS4 without an error (17/12: 12 Bleach
 * DLCs sent before the game was installed all "finished" in 4 s and none was there). For a DLC (pkg content type 0x1B
 * or 0x1C), finished means /user/addcont/<title>/<label>/ac.pkg exists. Returns 1 there, 0 missing, -1 not a DLC. */
static int dlc_landed(const char *pkg)
{
    unsigned char h[0x80];
    FILE *f = fopen(pkg, "rb");
    if (!f) return -1;
    size_t got = fread(h, 1, sizeof(h), f);
    fclose(f);
    if (got < sizeof(h) || memcmp(h, "\x7f" "CNT", 4) != 0) return -1;
    unsigned type = (unsigned)h[0x74] << 24 | (unsigned)h[0x75] << 16 | (unsigned)h[0x76] << 8 | h[0x77];
    if (type != 0x1B && type != 0x1C) return -1;
    char cid[37];
    memcpy(cid, h + 0x40, 36);
    cid[36] = 0;
    if (strlen(cid) != 36 || cid[6] != '-' || cid[19] != '-') return -1; /* JP0700-CUSA25090_00-BROS0ITMSCSET005 */
    char ac[128];
    snprintf(ac, sizeof(ac), "/user/addcont/%.9s/%.16s/ac.pkg", cid + 7, cid + 20);
    for (int i = 0; i < 10; i++) { /* the folder can show up a moment after BGFT's last report */
        if (access(ac, F_OK) == 0) {
            log_line("pkg_probe: the DLC is there (%s)", ac);
            return 1;
        }
        sleep(1);
    }
    log_line("pkg_probe: BGFT said finished but %s is not there -- the PS4 threw the DLC away (is the game installed?)", ac);
    return 0;
}

/* done, or the DLC error (code 0xD1C0000E: ours, not the PS4's; the page explains it) */
#define PS4DM_DLC_MISSING 0xD1C0000Eu
static void install_done(const char *pkg, const char *name)
{
    if (dlc_landed(pkg) == 0) {
        install_json_write(name, "error", 100, PS4DM_DLC_MISSING);
        return;
    }
    if (g_del_cur) { /* before "done" is written, so the page's last reading already says it */
        char why[PKG_PATH_MAX + 128];
        pthread_mutex_lock(&g_iq_lock);
        int again = 0; /* asked again meanwhile: that install still needs the file, and decides */
        for (int i = 0; i < g_iq_n; i++) again |= !strcmp(g_iq[i], pkg);
        pthread_mutex_unlock(&g_iq_lock);
        if (again) log_line("pkg_probe: %s stays for now: it waits to be installed again", pkg);
        else if (pkgdel_after_install("", pkg, 20, why, sizeof(why))) {
            g_del_n++;
            log_line("pkg_probe: %s deleted, as asked: the installed copy matches it (%s)", pkg, why);
        } else {
            g_del_kept_n++;
            log_line("pkg_probe: %s was to be deleted after installing, but is KEPT: %s", pkg, why);
        }
    }
    install_json_write(name, "done", 100, 0);
}

static void step(const char *s)
{
    snprintf(g_probe_step, sizeof(g_probe_step), "%s", s);
    log_step(g_probe_step); /* told in a crash line */
    log_line("pkg_probe: -> entering %s", s);
}

/* 0.15.37: if any SCE call does not return in time, say which one. On 09/12 getTitleIdFromPkg hung
 * forever for a pkg on the /user partition -- without this the daemon just looked frozen. */
static void *watchdog_thread(void *arg)
{
    (void)arg;
    for (int i = 0; i < 20 && !g_probe_done; i++) sleep(1);
    if (!g_probe_done) {
        /* Clear the install-busy guard so a hung install can no longer keep the daemon from ever being
         * taken over -- 20s is far longer than a real install call needs to return. */
        g_install_busy = 0;
        log_line("pkg_probe: WATCHDOG: step '%s' has not returned after 20s -- it is hung (this is the "
                 "result; the daemon itself is fine, this runs on its own detached thread, and takeover "
                 "is no longer blocked)", g_probe_step);
    }
    return NULL;
}

struct probe_arg {
    char pkg[256];
    uint64_t authid;
    int overwrite;    /* call sceAppInstUtilAppPrepareOverwritePkg first (updating an installed title) */
    int skip_titleid; /* don't call getTitleIdFromPkg (it hung on /user once; it is only diagnostic) */
    int use_bgft;     /* install via the BGFT service instead of sceAppInstUtilAppInstallPkg */
};

/* Reads the probe file. Format (one value per line):
 *   line 1: "init" (install nothing) or a .pkg path.
 *   line 2 (optional): authid hex. Default: SYSCORE for init, ShellCore for install (flatz).
 *   line 3 (optional): space-separated flags: "overwrite", "skiptitleid" and/or "bgft".
 *     "bgft" installs through the BGFT service (the path that actually promotes the pkg).
 * Returns 0 when the file is absent. */
static int read_probe(const char *state_dir, struct probe_arg *a)
{
    char fpath[256];
    snprintf(fpath, sizeof(fpath), "%s/pkg_probe.txt", state_dir);
    FILE *f = fopen(fpath, "r");
    if (!f) return 0;
    char line1[256] = "", line2[64] = "", line3[96] = "";
    if (!fgets(line1, sizeof(line1), f)) line1[0] = 0;
    if (!fgets(line2, sizeof(line2), f)) line2[0] = 0;
    if (!fgets(line3, sizeof(line3), f)) line3[0] = 0;
    fclose(f);
    line1[strcspn(line1, "\r\n")] = 0;
    line2[strcspn(line2, "\r\n")] = 0;
    line3[strcspn(line3, "\r\n")] = 0;
    char *p = line1;
    while (*p == ' ' || *p == '\t') p++;
    if (!*p || !strcmp(p, "init")) a->pkg[0] = 0;
    else snprintf(a->pkg, sizeof(a->pkg), "%s", p);
    a->authid = line2[0] ? strtoull(line2, NULL, 0)
                         : (a->pkg[0] ? SCE_AUTHID_SHELLCORE : (uint64_t)SCE_AUTHID_SYSCORE);
    a->overwrite = strstr(line3, "overwrite") != NULL;
    a->skip_titleid = strstr(line3, "skiptitleid") != NULL;
    a->use_bgft = strstr(line3, "bgft") != NULL;
    return 1;
}

/* 0.0.118 (report 33, 12.52): the service died in all 7 installs right after sceBgftServiceIntInit, where the user is
 * asked for. A mark is kept in the state folder while that step runs; found there at the next install, the step killed
 * the service, and it is skipped from then on (by this build: a newer one tries again). */
static void user_step_path(char *out, size_t n)
{
    snprintf(out, n, "%s/install_user.trying", g_pkg_state_dir);
}

static void user_step_mark(int on)
{
    char p[256];
    if (!g_pkg_state_dir[0]) return;
    user_step_path(p, sizeof(p));
    if (!on) {
        unlink(p);
        return;
    }
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "%d\n", PSDM_BUILD);
    fclose(f);
}

static int user_step_died(void)
{
    char p[256];
    int build = 0;
    if (!g_pkg_state_dir[0]) return 0;
    user_step_path(p, sizeof(p));
    FILE *f = fopen(p, "r");
    if (!f) return 0;
    if (fscanf(f, "%d", &build) != 1) build = 0;
    fclose(f);
    return build == PSDM_BUILD;
}

/* The user the app saw (src/tvpad.c writes it), or 1, the usual first user */
static int32_t app_user_id(void)
{
    char p[256];
    int id = 0;
    snprintf(p, sizeof(p), "%s/user_id", g_pkg_state_dir);
    FILE *f = fopen(p, "r");
    if (!f) return 1;
    if (fscanf(f, "%d", &id) != 1) id = 0;
    fclose(f);
    return id > 0 ? id : 1;
}

/* The foreground user id, needed for a BGFT task. Falls back to 1 (the usual first user) if the user
 * service will not answer. Keeps the module loaded. */
static int32_t bgft_foreground_user(void)
{
    int32_t uid = app_user_id();
    if (user_step_died()) {
        log_line("pkg_probe: asking the PS4 for the user ended this service in an earlier install: not asking, using user %d (%s)",
                 (int)uid, uid == 1 ? "fallback" : "from the app");
        return uid;
    }
    user_step_mark(1);
    step("dlopen libSceUserService");
    void *hu = dlopen(USERSVC_SPRX, RTLD_LAZY);
    if (!hu) {
        user_step_mark(0);
        log_line("pkg_probe: dlopen(%s) failed: %s -- using fallback user %d", USERSVC_SPRX, dlerror(), (int)uid);
        return uid;
    }
    log_line("pkg_probe: libSceUserService loaded (%p)", hu);
    int (*p_uinit)(const void *) = (int (*)(const void *))dlsym(hu, "sceUserServiceInitialize");
    int (*p_fg)(int32_t *) = (int (*)(int32_t *))dlsym(hu, "sceUserServiceGetForegroundUser");
    if (p_uinit) {
        step("sceUserServiceInitialize");
        int ri = p_uinit(NULL);
        log_line("pkg_probe: sceUserServiceInitialize() = 0x%x", ri);
    }
    if (p_fg) {
        int32_t u = -1;
        step("sceUserServiceGetForegroundUser");
        int rc = p_fg(&u);
        log_line("pkg_probe: sceUserServiceGetForegroundUser() = 0x%x, userId=%d", rc, (int)u);
        if (rc == 0 && u > 0) uid = u;
    }
    user_step_mark(0);
    return uid;
}

/* Install a local pkg through the BGFT service: init, register a storage task, start it, then watch the
 * task for a bit. The real install runs in the system service, out of our process, so it keeps going
 * even if this daemon is later taken over. Returns 0 if the task was registered. */
/* One heap for the daemon's whole life (0.16.50). It was a new 1 MB block on every install, never freed, while
 * BGFT only takes the first (the next inits answer 0x80990001, "already initialised"): the daemon has ~10 MB of
 * such blocks, so after ~8 installs every one failed with "heap alloc failed" (17/12: 12 DLCs of one game).
 * 0.16.54: taken when the daemon starts (bgft_heap_reserve), and from mmap when malloc has no 1 MB block left --
 * after two big downloads (peak 130 MB) the calloc failed during an update, AFTER the old app was uninstalled,
 * and the test app was gone (Kelvin, 18/12). */
static void *g_bgft_heap;

int bgft_heap_reserve(void)
{
    if (g_bgft_heap) return 1;
    g_bgft_heap = calloc(1, BGFT_HEAP_SIZE);
    if (!g_bgft_heap) {
        void *m = mmap(NULL, BGFT_HEAP_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (m != MAP_FAILED) {
            g_bgft_heap = m;
            log_line("pkg_probe: BGFT heap from mmap (malloc had no 1 MB block)");
        }
    }
    if (!g_bgft_heap) log_line("pkg_probe: no memory for the BGFT heap");
    return g_bgft_heap != NULL;
}

/* 0.0.106: the error the PS4 gave the last install after taking the task (0: none). bgft_install_local's return only
 * says whether the task was taken, and the log called a refused update "finished, rc=0x0". One install at a time. */
static unsigned g_task_err;

static int bgft_install_local(const char *pkg_in)
{
    g_task_err = 0;
    step("dlopen libSceBgft");
    void *hb = dlopen(BGFT_SPRX, RTLD_LAZY);
    if (!hb) {
        log_line("pkg_probe: dlopen(%s) FAILED: %s -- cannot go on", BGFT_SPRX, dlerror());
        return -1;
    }
    log_line("pkg_probe: libSceBgft loaded (%p)", hb);

    int (*p_init)(void *) = (int (*)(void *))dlsym(hb, "sceBgftServiceIntInit");
    int (*p_reg)(void *, int32_t *) =
        (int (*)(void *, int32_t *))dlsym(hb, "sceBgftServiceIntDownloadRegisterTaskByStorageEx");
    int (*p_prog)(int32_t, void *) = (int (*)(int32_t, void *))dlsym(hb, "sceBgftServiceDownloadGetProgress");
    int (*p_start)(int32_t) = (int (*)(int32_t))dlsym(hb, "sceBgftServiceIntDownloadStartTask");
    log_line("pkg_probe: bgft dlsym init=%p register=%p getProgress=%p start=%p", (void *)p_init, (void *)p_reg,
             (void *)p_prog, (void *)p_start);
    if (!p_init || !p_reg) {
        log_line("pkg_probe: a required BGFT symbol is missing -- cannot go on");
        return -1;
    }

    if (!bgft_heap_reserve()) {
        log_line("pkg_probe: BGFT heap alloc failed");
        return -1;
    }
    void *heap = g_bgft_heap;
    struct bgft_init_params ip = {heap, BGFT_HEAP_SIZE};
    step("sceBgftServiceIntInit");
    int rc = p_init(&ip);
    log_line("pkg_probe: sceBgftServiceIntInit() = 0x%x", rc);
    if (rc != 0 && (uint32_t)rc != BGFT_ALREADY_INIT) {
        log_line("pkg_probe: BGFT init REFUSED (0x%x) -- stopping (0x80990050 = null/NP session)", rc);
        return rc;
    }

    int32_t uid = bgft_foreground_user();

    step("size of the pkg");
    /* the size from the end of the file, not stat's st_size (wrong in the app's sandbox, see pkg.c): since 0.16.50
     * "done" waits for this many bytes, so a wrong size would make an install look unfinished */
    uint64_t sz = 0;
    long long fsz = file_size_of(pkg_in);
    if (fsz > 0)
        sz = (uint64_t)fsz;
    else
        log_line("pkg_probe: WARNING the size of %s could not be read (errno=%d) -- size left 0", pkg_in, errno);

    /* The BGFT service sees the global VFS: a pkg at /data/... must be given as /user/data/... */
    char url[PKG_PATH_MAX + 8];
    if (strncmp(pkg_in, "/data/", 6) == 0)
        snprintf(url, sizeof(url), "/user%s", pkg_in);
    else
        snprintf(url, sizeof(url), "%s", pkg_in);

    const char *name = strrchr(pkg_in, '/');
    name = name ? name + 1 : pkg_in;

    struct bgft_dl_param_ex ex;
    memset(&ex, 0, sizeof(ex));
    ex.params.userId = uid;
    ex.params.entitlementType = 5;
    ex.params.id = "";
    ex.params.contentUrl = url;
    ex.params.contentExUrl = NULL;
    ex.params.contentName = name;
    ex.params.iconPath = "";
    ex.params.skuId = NULL;
    ex.params.option = BGFT_OPT_DISABLE_CDN_QUERY_PARAM;
    ex.params.playgoScenarioId = "0";
    ex.params.releaseDate = NULL;
    ex.params.packageType = "";
    ex.params.packageSubType = "";
    ex.params.packageSize = sz;
    ex.slot = 0;

    log_line("pkg_probe: BGFT register: url=%s name=%s size=%llu uid=%d", url, name, (unsigned long long)sz,
             (int)uid);
    install_json_write(name, "installing", 0, 0);
    int32_t tid = -1;
    g_install_busy = 1; /* don't let a takeover interrupt the registration */
    step("sceBgftServiceIntDownloadRegisterTaskByStorageEx");
    rc = p_reg(&ex, &tid);
    log_line("pkg_probe: registerTaskByStorageEx = 0x%x, taskId=%d", rc, (int)tid);
    if (rc != 0 || tid < 0) {
        g_install_busy = 0;
        log_line("pkg_probe: BGFT register REFUSED -- paste this block (item 11 lists the codes; "
                 "0x80990050 = null session, 0x80990005/0x80020016 = bad args)");
        install_json_write(name, "error", 0, (unsigned)(rc ? rc : -1));
        return rc ? rc : -1;
    }

    if (p_start) {
        step("sceBgftServiceIntDownloadStartTask");
        int rs = p_start(tid);
        log_line("pkg_probe: startTask(%d) = 0x%x (the task often auto-starts anyway)", (int)tid, rs);
    }
    g_install_busy = 0;

    if (p_prog) {
        /* Honest progress: the "transferredTotal" field can briefly read a tiny sub-stage total (it did
         * for OrbisWeb -- 1.5MB/1.5MB -> a false "complete" at once), so never trust a single 100%.
         * Require two polls in a row that all read finished before calling it done; prefer the
         * copy/prepare percents, which ramp, for the number the app shows. */
        int done_streak = 0, same = 0;
        uint64_t last_tr = 0;
        int last_percent = 0;
        int finished = 0;
        static ratewin_t rate; /* one install at a time; static: about 1 KB */
        memset(&rate, 0, sizeof(rate));
        /* 0.16.50: how long to watch grows with the pkg (at least 3 min, about 10 MB/s, at most 1 h). Watching only
         * 3 min, a 39 GB game was over long before the install was. */
        long long polls = 90 + (long long)(sz / (20ULL * 1024 * 1024));
        if (polls > 1800) polls = 1800;
        for (long long i = 0; i < polls && !finished; i++) {
            sleep(2);
            struct bgft_progress pr;
            memset(&pr, 0, sizeof(pr));
            int rp = p_prog(tid, &pr);
            int percent = 0;
            if (sz > 0 && pr.transferred > 0)
                percent = (int)(pr.transferred * 100ULL / sz); /* of the whole pkg, not of the total seen so far */
            else if (pr.transferredTotal > 0)
                percent = (int)(pr.transferred * 100ULL / pr.transferredTotal);
            else if (pr.localCopyPercent > 0)
                percent = pr.localCopyPercent;
            else if (pr.preparingPercent > 0)
                percent = pr.preparingPercent;
            if (percent > 100) percent = 100;
            if (percent < last_percent) percent = last_percent; /* never go backwards in the UI */
            last_percent = percent;
            log_line("pkg_probe: progress[%lld]: rc=0x%x err=0x%x transferred=%llu/%llu localCopy=%d%% prep=%d%% "
                     "-> %d%%", i, rp, pr.errorResult, (unsigned long long)pr.transferred,
                     (unsigned long long)pr.transferredTotal, pr.localCopyPercent, pr.preparingPercent, percent);
            if (rp != 0) {
                /* The task left the queue: on PS4 that means the install finished (it is gone once
                 * promoted). Treat as done rather than error. */
                log_line("pkg_probe: getProgress rc=0x%x -- task no longer queued, treating as finished", rp);
                finished = 1;
                install_done(pkg_in, name);
                break;
            }
            if (pr.errorResult != 0) {
                log_line("pkg_probe: BGFT task error 0x%x -- install failed", pr.errorResult);
                g_task_err = (unsigned)pr.errorResult;
                install_json_write(name, "error", percent, (unsigned)pr.errorResult);
                finished = 1;
                break;
            }
            /* 0.16.50: the total BGFT reports grows while it copies (458752/458752, then 851968/851968 of a 6.6 MB pkg
             * with a 7 GB extraction slowing the disk), so "transferred == total" twice was a false "done": the
             * update said "installed" and the app opened in the old version. Done is the whole pkg copied. */
            /* ...but the copy can end a little short of the file's size (65994752 of a 67 MB pkg: the header is not
             * counted), so it is also done once the count stands still near the end: 3 polls (6 s) at 90 % or more,
             * or 15 polls (30 s) anywhere, which a copy that is still going never does. */
            same = pr.transferred > 0 && pr.transferred == last_tr ? same + 1 : 0;
            last_tr = pr.transferred;
            int near = sz == 0 || pr.transferred >= sz || (pr.transferred * 10ULL >= sz * 9ULL && same >= 3) || same >= 15;
            int all_done = pr.localCopyPercent >= 100 && pr.preparingPercent >= 100 &&
                           (pr.transferredTotal == 0 || pr.transferred >= pr.transferredTotal) && near;
            done_streak = all_done ? done_streak + 1 : 0;
            if (done_streak >= 2) {
                log_line("pkg_probe: BGFT task reports complete (the whole pkg, two polls in a row)");
                install_done(pkg_in, name);
                finished = 1;
                break;
            }
            /* the time left, from the copy's speed over the last 30 s; none in the last 1 %, where the PS4 finishes
             * without copying */
            long long eta = -1, t_now = now_ms();
            if (pr.transferred > 0) {
                ratewin_add(&rate, t_now, (long long)pr.transferred, 30000);
                double bps = ratewin_rate(&rate, t_now, (long long)pr.transferred);
                if (bps > 0 && sz > pr.transferred && percent < 99) eta = (long long)((double)(sz - pr.transferred) / bps);
                if (eta > 359999) eta = -1; /* standing still: not a time worth showing */
            }
            install_json_write_eta(name, "installing", percent < 1 ? 1 : percent, 0, eta);
        }
        if (!finished)
            log_line("pkg_probe: still installing after the watch window -- the system service carries on; "
                     "the app will keep showing the last percent");
    } else {
        log_line("pkg_probe: (no getProgress symbol -- cannot poll; watch the PS4 UI / Notifications)");
        install_json_write(name, "installing", 1, 0);
    }

    if (g_task_err) return 0; /* said above: nothing goes on in the system service */
    log_line("pkg_probe: BGFT task registered%s -- the install now runs in the system service and keeps "
             "going even if this daemon is taken over; watch the PS4 UI", p_start ? " and started" : "");
    return 0;
}

/* The whole diagnostic, run on its own detached thread so that a hung SCE call (seen 09/12 with
 * getTitleIdFromPkg on a /user pkg) never freezes the daemon's main loop or its takeover handling. */
static void *probe_thread(void *arg)
{
    struct probe_arg *a = arg;
    char *pkg = a->pkg;
    uint64_t want_authid = a->authid;

    log_line("pkg_probe: ===== PKG install diagnostic (daemon/README.md item 11) =====");
    log_line("pkg_probe: mode=%s, authid to try=0x%llx", pkg[0] ? "install" : "init-only (no install)",
             (unsigned long long)want_authid);

    uint64_t authid0 = kernel_get_ucred_authid(-1);
    log_line("pkg_probe: authid before swap = 0x%llx (uid=%d euid=%d)", (unsigned long long)authid0, (int)getuid(),
             (int)geteuid());

    step("dlopen");
    void *h = dlopen(APPINST_SPRX, RTLD_LAZY);
    if (!h) {
        log_line("pkg_probe: dlopen(%s) FAILED: %s -- cannot go on", APPINST_SPRX, dlerror());
        goto done;
    }
    log_line("pkg_probe: dlopen ok (%p)", h);

    fn_init_t p_init = (fn_init_t)dlsym(h, "sceAppInstUtilInitialize");
    fn_term_t p_term = (fn_term_t)dlsym(h, "sceAppInstUtilTerminate");
    fn_install_t p_install = (fn_install_t)dlsym(h, "sceAppInstUtilAppInstallPkg");
    fn_titleid_t p_titleid = (fn_titleid_t)dlsym(h, "sceAppInstUtilGetTitleIdFromPkg");
    fn_prepare_t p_prepare = (fn_prepare_t)dlsym(h, "sceAppInstUtilAppPrepareOverwritePkg");
    log_line("pkg_probe: dlsym init=%p term=%p installPkg=%p getTitleId=%p prepareOverwrite=%p",
             (void *)p_init, (void *)p_term, (void *)p_install, (void *)p_titleid, (void *)p_prepare);
    if (!p_init || !p_install) {
        log_line("pkg_probe: a required symbol is missing -- cannot go on");
        dlclose(h);
        goto done;
    }

    step("sceAppInstUtilInitialize");
    int rc_init = p_init();
    log_line("pkg_probe: sceAppInstUtilInitialize() = 0x%x", rc_init);

    step("kernel_set_ucred_authid");
    int rc_auth = kernel_set_ucred_authid(-1, want_authid);
    uint64_t authid1 = kernel_get_ucred_authid(-1);
    log_line("pkg_probe: kernel_set_ucred_authid(0x%llx) = %d, authid now = 0x%llx",
             (unsigned long long)want_authid, rc_auth, (unsigned long long)authid1);

    if (pkg[0] && a->use_bgft) {
        /* The path that actually promotes the pkg: AppInstUtil is initialized (above) and the authid is
         * ShellCore's; now hand a real install task to the BGFT service. */
        log_line("pkg_probe: install path = BGFT (sceBgftServiceInt*, local storage)");
        int rc_b = bgft_install_local(pkg);
        log_line("pkg_probe: BGFT install path returned 0x%x", rc_b);
    } else if (pkg[0]) {
        char titleid[48] = "";
        int is_app = 0;
        if (p_titleid && !a->skip_titleid) {
            step("sceAppInstUtilGetTitleIdFromPkg");
            int rc_tid = p_titleid(pkg, titleid, &is_app); /* 3 args now -- see fn_titleid_t */
            log_line("pkg_probe: getTitleIdFromPkg(%s) = 0x%x, titleid=\"%s\", isApp=%d", pkg, rc_tid, titleid, is_app);
        } else if (a->skip_titleid) {
            log_line("pkg_probe: (skipping getTitleIdFromPkg as asked)");
        }
        /* From here through the install call, the daemon must not step down for a takeover. */
        g_install_busy = 1;
        /* Updating a title that is already installed: the overwrite must be prepared first, or the
         * install writes over the live app and leaves it corrupted (seen 09/12). */
        if (a->overwrite) {
            if (!p_prepare) {
                log_line("pkg_probe: overwrite asked but sceAppInstUtilAppPrepareOverwritePkg is missing");
            } else {
                step("sceAppInstUtilAppPrepareOverwritePkg");
                int rc_prep = p_prepare(pkg);
                log_line("pkg_probe: sceAppInstUtilAppPrepareOverwritePkg(%s) = 0x%x", pkg, rc_prep);
            }
        }
        step("sceAppInstUtilAppInstallPkg");
        log_line("pkg_probe: calling sceAppInstUtilAppInstallPkg(%s)%s ...", pkg,
                 a->overwrite ? " [overwrite]" : "");
        int rc_ins = p_install(pkg, NULL);
        g_install_busy = 0;
        log_line("pkg_probe: sceAppInstUtilAppInstallPkg() = 0x%x", rc_ins);
        if (rc_ins == 0)
            log_line("pkg_probe: install was ACCEPTED (runs asynchronously) -- check the console UI and "
                     "Settings > System Storage; do NOT reinstall over FTP meanwhile");
        else
            log_line("pkg_probe: install was REFUSED with 0x%x -- paste this whole block back (item 11 lists "
                     "what each code means)", rc_ins);
    } else {
        log_line("pkg_probe: init-only mode: module, init and authid swap all done above, nothing installed");
    }

    /* put the daemon's own authid back, so the rest of its work is unaffected by the experiment */
    step("kernel_set_ucred_authid (restore)");
    int rc_restore = kernel_set_ucred_authid(-1, authid0);
    log_line("pkg_probe: authid restored to 0x%llx (= %d)", (unsigned long long)authid0, rc_restore);
    if (p_term) {
        step("sceAppInstUtilTerminate");
        int rc_t = p_term();
        log_line("pkg_probe: sceAppInstUtilTerminate() = 0x%x", rc_t);
    }
    dlclose(h);
    log_line("pkg_probe: ===== end of diagnostic =====");

done:
    g_install_busy = 0;
    g_probe_done = 1;
    free(a);
    return NULL;
}

/* Minimal "key":"value" string reader -- enough for the small inbox commands; paths carry no escaped
 * quotes in practice. */
static int json_find_str(const char *json, const char *key, char *out, size_t n)
{
    char pat[48];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return 0;
    p = strchr(p + strlen(pat), ':');
    if (!p) return 0;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') return 0;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < n) {
        if (*p == '\\' && p[1]) p++;
        out[i++] = *p++;
    }
    out[i] = 0;
    return 1;
}

struct install_job {
    char path[PKG_PATH_MAX];
};


static void *install_thread(void *arg)
{
    struct install_job *j = arg;
    log_thread_name("install");
    if (!j->path[0]) { /* started by a new request: let the rest of its row come in, then the first in order goes */
        sleep(INSTALL_GATHER_S);
        pthread_mutex_lock(&g_iq_lock);
        int got = iq_pop_locked(j->path, sizeof(j->path));
        if (!got) g_pkg_installing = 0;
        pthread_mutex_unlock(&g_iq_lock);
        if (!got) {
            free(j);
            return NULL;
        }
    }
    for (;;) {
        uint64_t authid0 = kernel_get_ucred_authid(-1);
        log_line("pkg_probe: install request: %s (authid 0x%llx -> ShellCore for the BGFT calls)", j->path,
                 (unsigned long long)authid0);
        auto_qkey_t k; /* read before: the PKG may be deleted by the end */
        int known = auto_qkey_of(j->path, &k);
        kernel_set_ucred_authid(-1, SCE_AUTHID_SHELLCORE);
        int rc = bgft_install_local(j->path);
        g_del_cur = 0;
        kernel_set_ucred_authid(-1, authid0);
        if (rc != 0 || g_task_err)
            log_line("pkg_probe: install of %s FAILED, error 0x%x%s", j->path, rc ? (unsigned)rc : g_task_err,
                     g_task_err == 0x80f00612u ? " (the update does not match the installed game)" : "");
        else log_line("pkg_probe: install of %s finished", j->path);
        if (rc == 0 && !g_task_err) { /* 0.16.59: a game installed here no longer waits on a failed download of it (no lock held) */
            if (known && k.rank == 0) auto_note_game_installed(k.tid);
        }
        pthread_mutex_lock(&g_iq_lock);
        if (g_iq_n == 0) {
            g_del_n = g_del_kept_n = 0;
            g_pkg_installing = 0;
            pthread_mutex_unlock(&g_iq_lock);
            break;
        }
        iq_pop_locked(j->path, sizeof(j->path));
        int left = g_iq_n;
        pthread_mutex_unlock(&g_iq_lock);
        log_line("pkg_probe: next install from the queue (%d more waiting)", left);
    }
    free(j);
    return NULL;
}

/* Inbox handler for {"cmd":"install","path":...}. Starts the BGFT install on its own thread (the poll
 * takes minutes, so it must not block the inbox drain) and returns 1 -- the command is used up. While an install
 * runs, the request waits in the queue. */
int pkg_install_apply_json(const char *json)
{
    char path[PKG_PATH_MAX] = "";
    if (!json_find_str(json, "path", path, sizeof(path)) || !path[0]) {
        log_line("pkg_probe: install command had no path -- dropped");
        return 1;
    }
    pthread_mutex_lock(&g_iq_lock);
    int added = iq_add_locked(path, json_bool(json, "delete", 0)), n = g_iq_n;
    if (g_pkg_installing) {
        pthread_mutex_unlock(&g_iq_lock);
        if (added == 0) log_line("pkg_probe: %s is already waiting to be installed", path);
        else if (added < 0) log_line("pkg_probe: the install queue is full -- the request for %s is dropped", path);
        else log_line("pkg_probe: an install is running -- %s waits in the queue (%d waiting)", path, n);
        return 1;
    }
    if (added <= 0) { /* nothing runs, so a duplicate cannot be; a full queue then is not possible either */
        pthread_mutex_unlock(&g_iq_lock);
        return 1;
    }
    struct install_job *j = calloc(1, sizeof(*j)); /* path "": the thread gathers the row first */
    if (!j) {
        pthread_mutex_unlock(&g_iq_lock);
        return 1;
    }
    g_pkg_installing = 1;
    pthread_mutex_unlock(&g_iq_lock);
    pthread_t th;
    if (pthread_create(&th, NULL, install_thread, j) != 0) {
        g_pkg_installing = 0;
        free(j);
        log_line("pkg_probe: could not start the install thread");
        return 1;
    }
    pthread_detach(th);
    return 1;
}

int pkg_install_busy(void)
{
    return g_pkg_installing;
}

void pkg_probe_run(const char *state_dir)
{
    pkg_install_init(state_dir); /* so a later inbox install knows where to write install.json */
    struct probe_arg *a = calloc(1, sizeof(*a));
    if (!a) return;
    if (!read_probe(state_dir, a)) {
        free(a);
        return;
    }

    /* one-shot: remove it now, so a crash or a reboot never replays the install on every boot */
    char fpath[256];
    snprintf(fpath, sizeof(fpath), "%s/pkg_probe.txt", state_dir);
    unlink(fpath);

    /* Detached: pkg_probe_run returns at once and the daemon's main loop (heartbeat, takeover, queue)
     * keeps running no matter what the SCE calls do. The watchdog names a hung step after 20s. */
    g_probe_done = 0;
    pthread_t th, wd;
    if (pthread_create(&th, NULL, probe_thread, a) != 0) {
        log_line("pkg_probe: could not start the probe thread");
        free(a);
        return;
    }
    pthread_detach(th);
    if (pthread_create(&wd, NULL, watchdog_thread, NULL) == 0) pthread_detach(wd);
}

/* ---- 0.16.43, the update notice: install a new version of the app itself ({"cmd":"selfupdate"}). ----
 * A full pkg with the same CONTENT_ID cannot go over the installed one (daemon/README.md item 81), and installing over
 * the RUNNING app corrupted it three times (item 11). So: the app hands this over and closes; here we wait until its
 * process is gone, check the file (SHA-256 and the title id in its header), uninstall the old version, and install the
 * new one through the same BGFT path as the Install button. The result goes to state_dir/selfupdate.json and to a PS4
 * notification. If anything fails after the uninstall, the pkg stays in /data/pkg for GoldHEN's Package Installer. */
#include "crypt.h"
#include "fs.h"
#include "ui_text.h"
#include <signal.h>

typedef int (*fn_uninstall_t)(const char *title_id);

struct selfupdate_job {
    char path[PKG_PATH_MAX], title[16], version[24], sha[65];
    int pid;
};

static const char *su_tr(const char *en, const char *pt, const char *tr)
{
    const char *c = ui_lang_code();
    return c[0] == 'p' ? pt : c[0] == 't' ? tr : en;
}

static void su_write(const char *state, const char *version, const char *error)
{
    if (!g_pkg_state_dir[0]) return;
    char tmp[256], fin[256];
    snprintf(tmp, sizeof(tmp), "%s/selfupdate.json.tmp", g_pkg_state_dir);
    snprintf(fin, sizeof(fin), "%s/selfupdate.json", g_pkg_state_dir);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "{\"state\":\"%s\",\"version\":\"", state);
    for (const char *p = version; *p; p++)
        if (*p != '"' && *p != '\\' && (unsigned char)*p >= 0x20) fputc(*p, f);
    fputs("\",\"error\":\"", f);
    for (const char *p = error; *p; p++)
        if (*p != '"' && *p != '\\' && (unsigned char)*p >= 0x20) fputc(*p, f);
    fprintf(f, "\",\"ts\":%lld}\n", (long long)time(NULL));
    fclose(f);
    rename(tmp, fin);
}

/* -1: the file could not be read (no memory, gone), 1: hex has its SHA-256. 0.16.54: open/read and a big_alloc
 * buffer -- the malloc(256 KB) failed in a daemon whose heap was empty, and the update said "the file does not
 * match" for a good file (Kelvin, 19/12). */
static int su_sha256(const char *path, char *hex)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    sha256_t c;
    sha256_init(&c);
    unsigned char *buf = big_alloc(256 * 1024);
    if (!buf) {
        close(fd);
        log_line("selfupdate: no memory to read %s", path);
        return -1;
    }
    ssize_t n;
    while ((n = read(fd, buf, 256 * 1024)) > 0) sha256_update(&c, buf, (size_t)n);
    int bad = n < 0;
    big_free(buf);
    close(fd);
    if (bad) return -1;
    uint8_t d[32];
    sha256_final(&c, d);
    for (int i = 0; i < 32; i++) snprintf(hex + i * 2, 3, "%02x", d[i]);
    return 1;
}

/* The title id from the pkg's own header: magic "\x7FCNT", CONTENT_ID at 0x40 ("IV0000-BREW00084_00-...") */
static int su_pkg_title(const char *path, char *out, size_t n)
{
    unsigned char h[0x70];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t got = fread(h, 1, sizeof(h), f);
    fclose(f);
    if (got < sizeof(h) || memcmp(h, "\x7f" "CNT", 4)) return 0;
    char cid[37];
    memcpy(cid, h + 0x40, 36);
    cid[36] = 0;
    if (strlen(cid) < 16 || cid[6] != '-') return 0;
    snprintf(out, n, "%.9s", cid + 7);
    return 1;
}

static int su_title_ok(const char *t)
{
    if (strlen(t) != 9) return 0;
    for (int i = 0; i < 4; i++)
        if (t[i] < 'A' || t[i] > 'Z') return 0;
    for (int i = 4; i < 9; i++)
        if (t[i] < '0' || t[i] > '9') return 0;
    return 1;
}

static void su_fail(const struct selfupdate_job *j, const char *why, int uninstalled)
{
    log_line("selfupdate: FAILED: %s", why);
    su_write("failed", j->version, why);
    if (uninstalled)
        notify_ps5(su_tr("The PS4DM update failed. Install %s with GoldHEN's Package Installer.",
                         "A atualização do PS4DM falhou. Instale %s pelo Package Installer do GoldHEN.",
                         "PS4DM güncellemesi başarısız oldu. %s dosyasını GoldHEN Package Installer ile kurun."), j->path);
    else
        notify_ps5(su_tr("The PS4DM update was not done: %s. The old app is still installed.",
                         "A atualização do PS4DM não foi feita: %s. O app antigo continua instalado.",
                         "PS4DM güncellemesi yapılamadı: %s. Eski uygulama kurulu kalmaya devam ediyor."), why);
}

static void *selfupdate_thread(void *arg)
{
    struct selfupdate_job *j = arg;
    log_line("selfupdate: ===== update of %s to %s, from %s =====", j->title, j->version, j->path);
    su_write("waiting", j->version, "");

    /* 1. the app must be gone: installing over the running app corrupted it before */
    int gone = 0;
    for (int i = 0; i < 120 && !gone; i++) { /* up to 60 s */
        if (j->pid <= 1 || (kill(j->pid, 0) != 0 && errno == ESRCH)) gone = 1;
        else usleep(500 * 1000);
    }
    if (!gone) {
        su_fail(j, su_tr("the app did not close in 60 s",
                         "o app não fechou em 60 s",
                         "uygulama 60 saniye içinde kapanmadı"), 0);
        goto out;
    }
    sleep(2); /* let the system finish closing it */
    log_line("selfupdate: the app (pid %d) is closed", j->pid);

    /* 2. the file: same SHA-256 the app checked, and the same title id as the app */
    char got[65] = "", tid[16] = "";
    int rs = su_sha256(j->path, got);
    if (rs < 0) {
        su_fail(j, su_tr("the update file could not be read; restart the PS4 and update again",
                         "não deu para ler o arquivo da atualização; reinicie o PS4 e atualize de novo",
                         "güncelleme dosyası okunamadı; PS4'ü yeniden başlatıp tekrar güncelleyin"), 0);
        goto out;
    }
    if (strcmp(got, j->sha)) {
        su_fail(j, su_tr("the update file does not match",
                         "o arquivo da atualização não confere",
                         "güncelleme dosyası eşleşmiyor"), 0);
        goto out;
    }
    if (!su_pkg_title(j->path, tid, sizeof(tid)) || strcmp(tid, j->title)) {
        char why[96];
        snprintf(why, sizeof(why), su_tr("the package is another app's (%s)",
                                         "o pacote é de outro app (%s)",
                                         "paket başka bir uygulamaya ait (%s)"), tid[0] ? tid : "?");
        su_fail(j, why, 0);
        goto out;
    }
    log_line("selfupdate: file checked (SHA-256 matches, title id %s)", tid);

    /* 3. everything the install needs is checked BEFORE the old version goes (0.16.54: the BGFT heap failed after
     * the uninstall, and the app was gone) */
    void *hb = dlopen(BGFT_SPRX, RTLD_LAZY);
    if (!hb || !dlsym(hb, "sceBgftServiceIntInit") || !dlsym(hb, "sceBgftServiceIntDownloadRegisterTaskByStorageEx")) {
        su_fail(j, su_tr("the system did not give the install call",
                         "o sistema não deu a função de instalar",
                         "sistem kurulum çağrısını vermedi"), 0);
        goto out;
    }
    if (!bgft_heap_reserve()) {
        su_fail(j, su_tr("no memory to install; restart the PS4 and update again",
                         "sem memória para instalar; reinicie o PS4 e atualize de novo",
                         "kurulum için bellek yetersiz; PS4'ü yeniden başlatıp tekrar güncelleyin"), 0);
        goto out;
    }
    /* 0.16.63: room for the new version, or the app would be gone with nothing in its place */
    off_t pkg_size = -1;
    int sfd = open(j->path, O_RDONLY);
    if (sfd >= 0) {
        pkg_size = lseek(sfd, 0, SEEK_END);
        close(sfd);
    }
    long long free_b = strcmp(j->title, "BREW00084") ? fs_test_free(g_pkg_state_dir, "teste-livre-servico.txt") : -1;
    if (free_b < 0) free_b = fs_free_bytes("/data");
    long long miss = fs_update_short((long long)pkg_size, 1, free_b);
    log_line("selfupdate: space: %lld bytes free, the pkg has %lld: %s", free_b, (long long)pkg_size,
             free_b < 0 || pkg_size < 0 ? "not known, going on" : miss ? "NOT enough" : "ok");
    if (miss) {
        char why[128];
        snprintf(why, sizeof(why), su_tr("not enough space, free up %.1f GB more",
                                         "falta espaço, libere mais %.1f GB",
                                         "yeterli alan yok, %.1f GB daha yer açın"), (double)(miss + 99999999) / 1e9);
        su_fail(j, why, 0);
        goto out;
    }
    log_line("selfupdate: the install is ready (BGFT and its heap): uninstalling the old version");

    /* 4. uninstall the old version (ShellCore's authid, as for the install) */
    void *h = dlopen(APPINST_SPRX, RTLD_LAZY);
    fn_init_t p_init = h ? (fn_init_t)dlsym(h, "sceAppInstUtilInitialize") : NULL;
    fn_uninstall_t p_un = h ? (fn_uninstall_t)dlsym(h, "sceAppInstUtilAppUnInstall") : NULL;
    if (!p_init || !p_un) {
        su_fail(j, su_tr("the system did not give the uninstall call",
                         "o sistema não deu a função de desinstalar",
                         "sistem kaldırma çağrısını vermedi"), 0);
        goto out;
    }
    uint64_t authid0 = kernel_get_ucred_authid(-1);
    kernel_set_ucred_authid(-1, SCE_AUTHID_SHELLCORE);
    g_install_busy = 1; /* no takeover from here until the BGFT task is registered */
    int rc_i = p_init();
    log_line("selfupdate: sceAppInstUtilInitialize() = 0x%x", rc_i);
    su_write("uninstalling", j->version, "");
    int rc_u = p_un(j->title);
    log_line("selfupdate: sceAppInstUtilAppUnInstall(%s) = 0x%x", j->title, rc_u);
    sleep(2);
    char app_pkg[64];
    snprintf(app_pkg, sizeof(app_pkg), "/user/app/%s/app.pkg", j->title);
    struct stat st;
    if (stat(app_pkg, &st) == 0) {
        kernel_set_ucred_authid(-1, authid0);
        g_install_busy = 0;
        char why[96];
        snprintf(why, sizeof(why), su_tr("the PS4 did not uninstall the old version (0x%x)",
                                         "o PS4 não desinstalou a versão antiga (0x%x)",
                                         "PS4 eski sürümü kaldıramadı (0x%x)"),
                 (unsigned)rc_u);
        su_fail(j, why, 0);
        goto out;
    }

    /* 5. install the new one (bgft_install_local clears g_install_busy once its task runs) */
    su_write("installing", j->version, "");
    int rc_b = bgft_install_local(j->path);
    kernel_set_ucred_authid(-1, authid0);
    g_install_busy = 0;
    log_line("selfupdate: BGFT install returned 0x%x", rc_b);
    for (int i = 0; i < 60 && stat(app_pkg, &st) != 0; i++) sleep(2); /* the system may still be copying */
    if (rc_b != 0 || stat(app_pkg, &st) != 0) {
        char why[96];
        snprintf(why, sizeof(why), su_tr("the PS4 refused to install the new version (0x%x)",
                                         "o PS4 recusou instalar a versão nova (0x%x)",
                                         "PS4 yeni sürümü kurmayı reddetti (0x%x)"),
                 (unsigned)rc_b);
        su_fail(j, why, 1);
        goto out;
    }
    log_line("selfupdate: done -- %s %s installed (%s, %lld bytes)", j->title, j->version, app_pkg, (long long)st.st_size);
    su_write("done", j->version, "");
    notify_ps5(su_tr("PS4DM updated to %s. Open the app again.",
                     "PS4DM atualizado para %s. Abra o app de novo.",
                     "PS4DM %s sürümüne güncellendi. Uygulamayı yeniden açın."), j->version);
out:
    free(j);
    /* installs asked during the update waited in the queue: start them now (0.16.50) */
    pthread_mutex_lock(&g_iq_lock);
    struct install_job *next = g_iq_n ? calloc(1, sizeof(*next)) : NULL;
    if (next) iq_pop_locked(next->path, sizeof(next->path));
    pthread_t th;
    if (next && pthread_create(&th, NULL, install_thread, next) == 0) pthread_detach(th);
    else {
        free(next);
        g_pkg_installing = 0;
    }
    pthread_mutex_unlock(&g_iq_lock);
    return NULL;
}

int pkg_selfupdate_apply_json(const char *json)
{
    struct selfupdate_job *j = calloc(1, sizeof(*j));
    if (!j) return 1;
    char pid_s[16] = "";
    json_find_str(json, "path", j->path, sizeof(j->path));
    json_find_str(json, "title", j->title, sizeof(j->title));
    json_find_str(json, "version", j->version, sizeof(j->version));
    json_find_str(json, "sha", j->sha, sizeof(j->sha));
    const char *pp = strstr(json, "\"pid\":");
    if (pp) snprintf(pid_s, sizeof(pid_s), "%d", atoi(pp + 6));
    j->pid = atoi(pid_s);
    size_t pl = strlen(j->path);
    /* only a .pkg in /data/pkg, a real title id and a full SHA-256: nothing else is installed this way */
    if (strncmp(j->path, "/data/pkg/", 10) || strstr(j->path, "/../") || pl < 15 || strcmp(j->path + pl - 4, ".pkg") ||
        !su_title_ok(j->title) || strlen(j->sha) != 64 || !j->version[0]) {
        log_line("selfupdate: a malformed request was dropped (path %s, title %s)", j->path, j->title);
        free(j);
        return 1;
    }
    pthread_mutex_lock(&g_iq_lock);
    if (g_pkg_installing) {
        pthread_mutex_unlock(&g_iq_lock);
        su_fail(j, su_tr("another install is running", "outra instalação está rodando", "başka bir kurulum devam ediyor"), 0);
        free(j);
        return 1;
    }
    g_pkg_installing = 1;
    pthread_mutex_unlock(&g_iq_lock);
    pthread_t th;
    if (pthread_create(&th, NULL, selfupdate_thread, j) != 0) {
        g_pkg_installing = 0;
        free(j);
        log_line("selfupdate: could not start its thread");
        return 1;
    }
    pthread_detach(th);
    return 1;
}

#else /* not built into the daemon (app/host build): no-op stubs */
int bgft_heap_reserve(void)
{
    return 0;
}

void pkg_probe_run(const char *state_dir)
{
    (void)state_dir;
}

int pkg_probe_install_busy(void)
{
    return 0;
}

void pkg_install_init(const char *state_dir)
{
    (void)state_dir;
}

int pkg_install_apply_json(const char *json)
{
    (void)json;
    return 1;
}

int pkg_install_busy(void)
{
    return 0;
}

int pkg_selfupdate_apply_json(const char *json)
{
    (void)json;
    return 1;
}

#endif
