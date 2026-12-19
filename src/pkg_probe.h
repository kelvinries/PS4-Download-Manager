#ifndef PKG_PROBE_H
#define PKG_PROBE_H

/* Diagnostic only (0.15.36, experimental -- daemon/README.md item 11). Runs ONCE, in the daemon, when
 * state_dir/pkg_probe.txt exists, then deletes that file. It walks the libSceAppInstUtil PKG-install
 * path step by step and logs the return code of each step to daemon.txt, WITHOUT installing anything
 * unless the probe file names a real package. The point is to find out where, and with which error,
 * PKG install stops on this console -- the one thing still missing to decide how (or whether) to bring
 * the feature back. No app, no web button, no inbox: the probe file is dropped over the GoldHEN FTP
 * (port 2121), matching how the state files are already inspected.
 *
 * state_dir/pkg_probe.txt format (one value per line):
 *   line 1: "init"  -> only load the module, initialize it and swap authid; install NOTHING.
 *           a path  -> also call sceAppInstUtilAppInstallPkg() on that .pkg.
 *   line 2 (optional): an authid in hex to swap to before the call. Absent -> SYSCORE for "init",
 *           ShellCore (0x3800000000000010) for an install (the one flatz says the install path wants).
 *   line 3 (optional): space-separated flags:
 *           "overwrite"   -> call sceAppInstUtilAppPrepareOverwritePkg() first (REQUIRED when updating
 *                            a title that is already installed, or the live app is left corrupted).
 *           "skiptitleid" -> do not call getTitleIdFromPkg (diagnostic only).
 *
 * DANGER: never point this at a .pkg whose title id is already installed WITHOUT "overwrite" -- a
 * failed/partial install corrupts the installed app (confirmed on hardware 09/12). Prefer a throwaway
 * title id for install tests. Runs on a detached thread with a watchdog, so a hung SCE call never
 * freezes the daemon. A no-op when the file is absent, or when not built into the daemon. */
void pkg_probe_run(const char *state_dir);

/* 0.16.54: takes the BGFT heap now (1 MB, malloc or mmap), while the daemon's memory is fresh. 1 when it is there. */
int bgft_heap_reserve(void);

/* 1 while a PKG install is actually in progress (prepare + install call). The daemon's main loop must
 * NOT step down for a takeover while this is 1, or the install is killed mid-flight and the app is left
 * corrupted (daemon/README.md item 11). Auto-clears if the install hangs past the watchdog. Always 0
 * when not built into the daemon. */
int pkg_probe_install_busy(void);

/* Real PKG-install feature (daemon side). pkg_install_init() records where install.json goes;
 * pkg_install_apply_json() is the inbox handler for {"cmd":"install","path":...} (see
 * dl_set_install_handler()); pkg_install_busy() is 1 while an install runs. All no-ops / 0 in the
 * app build. */
void pkg_install_init(const char *state_dir);
int pkg_install_apply_json(const char *json);
int pkg_install_busy(void);
/* 0.16.43: inbox handler for {"cmd":"selfupdate",...} -- the app's own new version (see src/update.h) */
int pkg_selfupdate_apply_json(const char *json);

#endif /* PKG_PROBE_H */
