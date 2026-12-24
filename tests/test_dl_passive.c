#define _GNU_SOURCE
/* Passive mode: when a daemon.heartbeat file is fresh, dl_init() must not run the real scheduler
 * (no network, no queue.json writes of its own) and every mutation must be relayed as a small JSON
 * command under state_dir/inbox/, for the daemon to pick up and apply. See daemon/README.md for the
 * protocol this exercises. */

#include "dl.h"
#include "fs.h"
#include "history.h"
#include "json.h"
#include "log.h"
#include "settings.h"
#include "util.h"

#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

static int g_checks, g_failures;

/* Plays the daemon for dl_relay_fsop(): waits for the command in inbox/, answers in fsop.json */
typedef struct { char inbox[512], state[512], seen[2048]; int ok; } fsop_sim_t;
static void *fsop_sim(void *arg)
{
    fsop_sim_t *sim = arg;
    for (int t = 0; t < 50; t++) {
        DIR *dp = opendir(sim->inbox);
        struct dirent *e;
        char path[1100] = "";
        while (dp && (e = readdir(dp)) != NULL)
            if (e->d_name[0] != '.' && strstr(e->d_name, ".json") && !strstr(e->d_name, ".tmp")) snprintf(path, sizeof(path), "%s/%s", sim->inbox, e->d_name);
        if (dp) closedir(dp);
        if (path[0]) {
            FILE *f = fopen(path, "rb");
            size_t k = f ? fread(sim->seen, 1, sizeof(sim->seen) - 1, f) : 0;
            sim->seen[k] = 0;
            if (f) fclose(f);
            unlink(path);
            char ans[256], fp[600];
            snprintf(ans, sizeof(ans), "{\"tag\":%lld,\"ok\":%s,\"error\":\"%s\"}", (long long)json_num(sim->seen, "tag", 0),
                     sim->ok ? "true" : "false", sim->ok ? "" : "a file or folder with that name exists");
            snprintf(fp, sizeof(fp), "%s/fsop.json", sim->state);
            f = fopen(fp, "wb");
            if (f) { fputs(ans, f); fclose(f); }
            return NULL;
        }
        usleep(100000);
    }
    return NULL;
}

static void check(int ok, const char *what)
{
    g_checks++;
    if (!ok) {
        g_failures++;
        printf("FAIL: %s\n", what);
    }
}

/* How many files sit in dir right now (ignoring . and ..). If exactly one, *sole gets its path. */
static int inbox_count(const char *dir, char *sole, size_t n)
{
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    int c = 0;
    struct dirent *e;
    if (sole) sole[0] = 0;
    while ((e = readdir(dp)) != NULL) {
        if (e->d_name[0] == '.') continue;
        c++;
        if (sole) snprintf(sole, n, "%s/%s", dir, e->d_name);
    }
    closedir(dp);
    return c;
}

static void clear_dir(const char *dir)
{
    DIR *dp = opendir(dir);
    if (!dp) return;
    struct dirent *e;
    char path[600];
    while ((e = readdir(dp)) != NULL) {
        if (e->d_name[0] == '.') continue;
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        unlink(path);
    }
    closedir(dp);
}

static char *slurp(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    static char buf[8192];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = 0;
    fclose(f);
    return buf;
}

/* Simulates the daemon side still touching daemon.heartbeat while dl_init()'s fallback check (see
 * daemon_alive() in src/dl.c) is mid-wait: sleeps briefly, then rewrites the file's content to a
 * larger number, the same way the real heartbeat_touch() overwrites it with a fresh epoch every
 * 250ms. The fallback compares this content, not the filesystem mtime (exFAT-style mtimes are
 * commonly quantized to whole seconds or coarser, which content isn't), so that's what has to move. */
static void *hb_toucher_thread(void *arg)
{
    const char *path = (const char *)arg;
    sleep_ms(700);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "999999\n");
        fclose(f);
    }
    return NULL;
}

int main(void)
{
    char root[] = "/tmp/ps4dm_passive_XXXXXX";
    if (!mkdtemp(root)) {
        printf("mkdtemp failed\n");
        return 1;
    }
    char state[512], inbox[512], hb[512], dldir[512], qpath[600];
    snprintf(state, sizeof(state), "%s/state", root);
    snprintf(inbox, sizeof(inbox), "%s/inbox", state);
    snprintf(hb, sizeof(hb), "%s/daemon.heartbeat", state);
    snprintf(dldir, sizeof(dldir), "%s/downloads", root);
    snprintf(qpath, sizeof(qpath), "%s/queue.json", state);
    mkdir(state, 0755);
    mkdir(dldir, 0755);
    log_init(NULL);
    const char *roots[] = { root };
    fs_set_roots(roots, 1);
    history_init(state);
    settings_init(state);

    char err[192];

    /* ---- 1. No heartbeat yet: behaves exactly like today (this process owns the queue). ---- */
    check(dl_init(state), "dl_init (active) starts");
    int id = dl_add("http://example.invalid/a.bin", dldir, "", 0, 0, NULL, err, sizeof(err));
    check(id > 0, "active dl_add returns a real, positive id");
    check(!dl_is_passive(), "active: dl_is_passive() says no");
    check(!dl_relay_extract("/x.zip", dldir, "", 1, 0, 0, err, sizeof(err)), "active: an extraction is never relayed");
    check(!dl_relay_install("/x.pkg", 0, err, sizeof(err)), "active: an install is never relayed");
    sleep_ms(400); /* the scheduler saves queue.json on its own tick (every 250ms), not synchronously */
    struct stat qst;
    check(stat(qpath, &qst) == 0, "active mode writes queue.json itself");
    dl_remove(id);
    dl_stop();

    /* ---- 2. A fresh heartbeat: dl_init() must switch to passive and never touch queue.json. ---- */
    unlink(qpath);
    FILE *hf = fopen(hb, "w");
    check(hf != NULL, "can create a fake heartbeat file");
    if (hf) {
        fprintf(hf, "{\"pid\":1,\"ts\":0}\n");
        fclose(hf);
    }
    check(dl_init(state), "dl_init (passive) starts");
    sleep_ms(50);

    char sole[600];
    int pending = dl_add("http://example.invalid/b.bin", dldir, "b.bin", 4, 0, NULL, err, sizeof(err));
    check(pending < 0, "passive dl_add returns a negative pending id, not a real one");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1, "passive dl_add drops exactly one inbox command");
    char *add_json = sole[0] ? slurp(sole) : NULL;
    check(add_json && strstr(add_json, "\"cmd\":\"add\"") != NULL, "the inbox file is an \"add\" command");
    /* 0.16.32: it carries when it was written, first, and is still one JSON object */
    check(add_json && !strncmp(add_json, "{\"ts\":", 6) && json_num(add_json, "ts", 0) > 1700000000 &&
              json_get(add_json, "url") != NULL,
          "the inbox command carries its time (ts)");
    check(add_json && strstr(add_json, "example.invalid/b.bin") != NULL, "the inbox \"add\" carries the url");
    check(stat(qpath, &qst) != 0, "passive dl_add never writes queue.json");

    check(dl_set_sha256(pending, "0123456789abcdef" "0123456789abcdef" "0123456789abcdef" "0123456789abcdef"), "sha256 folds into the pending add");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1, "folding the sha256 does not create a second file");
    char *add_json2 = sole[0] ? slurp(sole) : NULL;
    check(add_json2 && strstr(add_json2, "\"sha256\":\"0123456789abcdef0123456789abcdef") != NULL, "the hash landed in that same \"add\" command");
    clear_dir(inbox);

    /* A pending (negative) id is not yet real on disk: nothing to pause/resume/retry/remove for it. */
    check(dl_pause(pending) == 0, "pause on a still-pending id is refused");
    check(dl_resume(pending) == 0, "resume on a still-pending id is refused");
    check(dl_remove(pending) == 0, "remove on a still-pending id is refused");
    check(inbox_count(inbox, NULL, 0) == 0, "none of those wrote a stray inbox file");

    /* Once the daemon has applied an add, the app only knows its id from queue.json (a real, positive
     * one) -- simulate that and check every relay writes the right command. */
    check(dl_pause(42) == 1, "pause on a real id is relayed");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1 && strstr(slurp(sole), "\"cmd\":\"pause\",\"id\":42") != NULL, "pause command is correct");
    clear_dir(inbox);

    check(dl_resume(42) == 1, "resume on a real id is relayed");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1 && strstr(slurp(sole), "\"cmd\":\"resume\",\"id\":42") != NULL, "resume command is correct");
    clear_dir(inbox);

    check(dl_retry(42, 1, NULL) == 1, "retry on a real id is relayed");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1 && strstr(slurp(sole), "\"cmd\":\"retry\",\"id\":42,\"insecure\":1") != NULL, "retry command is correct");
    clear_dir(inbox);

    check(dl_retry(42, -1, "s3nh\"a") == 1, "retry with a password is relayed");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1 && strstr(slurp(sole), "\"cmd\":\"retry\",\"id\":42,\"insecure\":-1,\"pass\":\"s3nh\\\"a\"") != NULL,
          "retry command carries the password, escaped");
    clear_dir(inbox);
    check(dl_retry(42, -1, "a\nb") == 0, "a password with a line break is refused");
    clear_dir(inbox);

    check(dl_remove(42) == 1, "remove on a real id is relayed");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1 && strstr(slurp(sole), "\"cmd\":\"remove\",\"id\":42") != NULL, "remove command is correct");
    clear_dir(inbox);

    check(dl_clear_finished() == 1, "clear_finished is relayed (no id of its own, so no real count to give back)");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1 && strstr(slurp(sole), "\"cmd\":\"clear_finished\"") != NULL, "clear_finished command is correct");
    clear_dir(inbox);

    check(dl_set_sha256(42, "ffffffffffffffff" "ffffffffffffffff" "ffffffffffffffff" "ffffffffffffffff") == 1, "set_sha256 on a real id is relayed");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1 && strstr(slurp(sole), "\"cmd\":\"set_sha256\",\"id\":42") != NULL, "set_sha256 command is correct");
    clear_dir(inbox);

    char uerr[192];
    check(dl_set_url(42, "http://example.invalid/new.bin", NULL, 1, uerr, sizeof(uerr)) == 1, "set_url on a real id is relayed");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1 && strstr(slurp(sole), "\"cmd\":\"set_url\",\"id\":42") != NULL, "set_url command is correct");
    clear_dir(inbox);

    check(dl_is_passive(), "passive: dl_is_passive() says yes");
    check(dl_relay_extract("/data/pkg/a.part1.rar", "/data/pkg", "s3cr\"et", 1, 1, 5005, err, sizeof(err)) == 1, "passive: an extraction is relayed");
    {
        const char *j = inbox_count(inbox, sole, sizeof(sole)) == 1 ? slurp(sole) : "";
        char v[64] = "";
        check(strstr(j, "\"cmd\":\"extract\"") != NULL, "the extract command is correct");
        check(json_str(j, "password", v, sizeof(v)) && !strcmp(v, "s3cr\"et"), "it carries the password, escaped");
        check(json_str(j, "path", v, sizeof(v)) && !strcmp(v, "/data/pkg/a.part1.rar"), "and the archive path");
        check(json_bool(j, "subfolder", 0) == 1 && json_bool(j, "delete", 0) == 1, "and both options");
        check((long long)json_num(j, "tag", 0) == 5005, "and the number the page waits for (0.16.22)");
    }
    clear_dir(inbox);

    /* 0.16.13: copy/move/delete are relayed too, with the number the page then waits for */
    {
        const char *two[] = { "/data/rpcs3/games/a.iso", "/data/pkg/b \"c\".rar" };
        check(dl_relay_fileop("move", two, 2, "/mnt/usb0", 777, err, sizeof(err)) == 1, "passive: a move is relayed");
        const char *j = inbox_count(inbox, sole, sizeof(sole)) == 1 ? slurp(sole) : "";
        char v[128] = "";
        check(strstr(j, "\"cmd\":\"fileop\"") && json_str(j, "op", v, sizeof(v)) && !strcmp(v, "move"), "the fileop command is correct");
        check(json_num(j, "tag", 0) == 777 && json_str(j, "to", v, sizeof(v)) && !strcmp(v, "/mnt/usb0"), "it carries the number and the target");
        const char *p = json_get(j, "paths"), *item;
        int n = 0, second_ok = 0;
        while (p && (p = json_next(p, &item)) != NULL) {
            n++;
            if (n == 2) second_ok = json_str_at(item, v, sizeof(v)) && !strcmp(v, "/data/pkg/b \"c\".rar");
        }
        check(n == 2 && second_ok, "and both paths, escaped");
    }
    clear_dir(inbox);

    /* 0.16.13: rename / new folder go to the daemon too, and the app returns its answer */
    {
        fsop_sim_t sim;
        memset(&sim, 0, sizeof(sim));
        snprintf(sim.inbox, sizeof(sim.inbox), "%s", inbox);
        snprintf(sim.state, sizeof(sim.state), "%s", state);
        sim.ok = 1;
        pthread_t th;
        pthread_create(&th, NULL, fsop_sim, &sim);
        int ok = dl_relay_fsop("rename", "/data/rpcs3/games/a.iso", "b.iso", err, sizeof(err));
        pthread_join(th, NULL);
        char v[128] = "";
        check(ok == 1, "passive: a rename relayed to the daemon returns its ok");
        check(strstr(sim.seen, "\"cmd\":\"fsop\"") && json_str(sim.seen, "op", v, sizeof(v)) && !strcmp(v, "rename") &&
              json_str(sim.seen, "name", v, sizeof(v)) && !strcmp(v, "b.iso"), "the fsop command is correct");
        memset(&sim.seen, 0, sizeof(sim.seen));
        sim.ok = 0;
        pthread_create(&th, NULL, fsop_sim, &sim);
        err[0] = 0;
        ok = dl_relay_fsop("mkdir", "/data/pkg/nova", NULL, err, sizeof(err));
        pthread_join(th, NULL);
        check(ok == 0 && strstr(err, "exists"), "passive: a refused mkdir returns the daemon's reason");
    }
    clear_dir(inbox);

    /* 0.16.14: a folder the app cannot see (a USB drive is outside its sandbox) is left for the daemon to check */
    {
        int id = dl_add("http://example.invalid/big.pkg", "/mnt/usb0/jogos", "", 4, 0, NULL, err, sizeof(err));
        const char *j = inbox_count(inbox, sole, sizeof(sole)) == 1 ? slurp(sole) : "";
        char v[128] = "";
        check(id < 0, "passive: a download to a folder only the daemon sees is relayed");
        check(json_str(j, "dir", v, sizeof(v)) && !strcmp(v, "/mnt/usb0/jogos"), "with that folder, for the daemon to check");
        clear_dir(inbox);
        check(dl_add("http://example.invalid/big.pkg", "relative/dir", "", 4, 0, NULL, err, sizeof(err)) == 0, "a relative folder is still refused");
        check(dl_add("http://example.invalid/big.pkg", "/mnt/usb0/../../etc", "", 4, 0, NULL, err, sizeof(err)) == 0, "and a folder with /../");
        clear_dir(inbox);
    }

    /* 0.15.40: a PKG install is relayed the same way (only the daemon can install). */
    check(dl_relay_install("/data/pkg/Homebrew-v01.07.pkg", 0, err, sizeof(err)) == 1, "passive: an install is relayed");
    {
        const char *j = inbox_count(inbox, sole, sizeof(sole)) == 1 ? slurp(sole) : "";
        char v[128] = "";
        check(strstr(j, "\"cmd\":\"install\"") != NULL, "the install command is correct");
        check(json_str(j, "path", v, sizeof(v)) && !strcmp(v, "/data/pkg/Homebrew-v01.07.pkg"), "it carries the pkg path");
        check(json_bool(j, "delete", 1) == 0, "without the switch, the PKG is not to be deleted");
    }
    clear_dir(inbox);
    /* 0.0.109: the switch "delete the PKG after installing" */
    check(dl_relay_install("/data/pkg/a \"delete\" b.pkg", 1, err, sizeof(err)) == 1, "passive: an install with the switch is relayed");
    check(json_bool(inbox_count(inbox, sole, sizeof(sole)) == 1 ? slurp(sole) : "", "delete", 0) == 1, "it says to delete the PKG after");
    clear_dir(inbox);

    /* 0.0.105: the daemon's install.json reaches the page, with the time left */
    {
        char ip[600];
        snprintf(ip, sizeof(ip), "%s/install.json", state);
        FILE *f = fopen(ip, "w");
        if (f) {
            fprintf(f, "{\"name\":\"[SPSX]-Game.pkg\",\"state\":\"installing\",\"percent\":41,\"error\":0,\"queued\":2,\"eta\":95,\"ts\":%lld}\n", (long long)time(NULL));
            fclose(f);
        }
        sleep_ms(2100);
        jb_t b;
        jb_init(&b);
        dl_state_json(&b);
        check(b.buf && strstr(b.buf, "\"install\":{\"name\":\"[SPSX]-Game.pkg\",\"state\":\"installing\",\"percent\":41,\"eta\":95,\"queued\":2"),
              "passive: the page gets the install's percent, time left and queue");
        jb_free(&b);
        unlink(ip);
    }

    dl_stop();
    check(stat(qpath, &qst) != 0, "passive dl_stop() never writes queue.json either");

    /* ---- 3. A heartbeat that looks stale by this process's own clock, but is still being touched
     * right now by whoever wrote it -- the real situation found on console hardware 08/12: the app
     * (OpenOrbis, sandboxed) and the daemon (elfldr, unsandboxed) can disagree about "now" by much
     * more than HEARTBEAT_FRESH_S even while the daemon has been alive and ticking for hours. dl_init()
     * must still land on passive by noticing the file keeps moving, not by trusting the mismatched
     * clock. ---- */
    clear_dir(inbox);
    unlink(qpath);
    hf = fopen(hb, "w");
    check(hf != NULL, "can create a backdated fake heartbeat file");
    if (hf) {
        fprintf(hf, "0\n");
        fclose(hf);
    }
    struct timeval tv[2];
    gettimeofday(&tv[0], NULL);
    tv[0].tv_sec -= 3600; /* an hour "in the past" by this process's own clock */
    tv[1] = tv[0];
    check(utimes(hb, tv) == 0, "can backdate the heartbeat file's mtime");

    pthread_t toucher;
    check(pthread_create(&toucher, NULL, hb_toucher_thread, hb) == 0, "can start the background toucher");
    check(dl_init(state), "dl_init (passive via live-touch fallback) starts");
    pthread_join(toucher, NULL);
    int pending2 = dl_add("http://example.invalid/c.bin", dldir, "c.bin", 4, 0, NULL, err, sizeof(err));
    check(pending2 < 0, "a clock-skewed-but-alive heartbeat is still detected as passive");
    dl_stop();

    /* ---- 4. Reported on console 09/12: with a finished download in the list, the one the daemon was
     * running showed "queued" in the app (bytes and bar moving, only the badge wrong). The daemon now
     * writes "running" to queue.json, and a passive app must show it as such -- with a speed worked out
     * from how "done" moves, since the daemon's speed is not in its files. ---- */
    clear_dir(inbox);
    /* the "Clear log" button (0.16.59) asks the service: its log is not touched from here */
    clear_dir(inbox);
    check(dl_clear_daemon_log(), "passive clear log is accepted");
    check(inbox_count(inbox, sole, sizeof(sole)) == 1, "passive clear log drops one inbox command");
    {
        char *cj = slurp(sole);
        check(cj && strstr(cj, "\"cmd\":\"clear_log\""), "it is a \"clear_log\" command");
    }
    clear_dir(inbox);
    {
        char json[1200], part[700];
        snprintf(json, sizeof(json),
                 "{\"next_id\":3,\"downloads\":["
                 "{\"id\":1,\"url\":\"http://example.invalid/old.bin\",\"dir\":\"%s\",\"name\":\"old.bin\",\"conns\":4,\"insecure\":0,"
                 "\"state\":\"done\",\"size\":100,\"done\":100,\"error\":\"\",\"cert_error\":0,\"page_error\":0},"
                 "{\"id\":2,\"url\":\"http://example.invalid/new.bin\",\"dir\":\"%s\",\"name\":\"new.bin\",\"conns\":4,\"insecure\":0,"
                 "\"state\":\"running\",\"size\":10000000,\"done\":0,\"error\":\"\",\"cert_error\":0,\"page_error\":0}]}\n",
                 dldir, dldir);
        FILE *f = fopen(qpath, "wb");
        if (f) {
            fputs(json, f);
            fclose(f);
        }
        snprintf(part, sizeof(part), "%s/new.bin.part.json", dldir);
        f = fopen(part, "wb");
        if (f) {
            fputs("{\"size\":10000000,\"ranges\":1,\"etag\":\"\",\"lastmod\":\"\",\"segs\":[[0,1000000,9999999]]}\n", f);
            fclose(f);
        }
        hf = fopen(hb, "w");
        if (hf) {
            fprintf(hf, "%lld\n", (long long)time(NULL));
            fclose(hf);
        }
        check(dl_init(state), "dl_init (passive, finished + running in the queue) starts");
        char st[16] = "";
        jb_t b;
        jb_init(&b);
        jb_printf(&b, "{");
        dl_state_json(&b);
        jb_printf(&b, "}");
        const char *arr = json_get(b.buf, "downloads"), *item;
        for (const char *q = arr ? json_next(arr, &item) : NULL; q; q = json_next(q, &item))
            if ((int)json_num(item, "id", 0) == 2) json_str(item, "state", st, sizeof(st));
        check(!strcmp(st, "running"), "passive: the daemon's running download shows as running, not queued");
        jb_free(&b);

        /* the daemon's .part.json moves on: 1 MB more every 2s or so */
        sleep_ms(1600);
        f = fopen(part, "wb");
        if (f) {
            fputs("{\"size\":10000000,\"ranges\":1,\"etag\":\"\",\"lastmod\":\"\",\"segs\":[[0,2000000,9999999]]}\n", f);
            fclose(f);
        }
        sleep_ms(1700);
        double speed = 0;
        long long eta = -1;
        jb_init(&b);
        jb_printf(&b, "{");
        dl_state_json(&b);
        jb_printf(&b, "}");
        arr = json_get(b.buf, "downloads");
        for (const char *q = arr ? json_next(arr, &item) : NULL; q; q = json_next(q, &item))
            if ((int)json_num(item, "id", 0) == 2) {
                speed = json_num(item, "speed", 0);
                eta = (long long)json_num(item, "eta", -1);
            }
        check(speed > 100000 && speed < 2000000, "passive: a speed is worked out from how the daemon's progress moves");
        check(eta > 0, "passive: and a time left from it");
        jb_free(&b);

        /* a daemon that publishes its own numbers: they win over what the app works out */
        f = fopen(qpath, "wb");
        if (f) {
            fprintf(f, "{\"next_id\":3,\"downloads\":[{\"id\":2,\"url\":\"http://example.invalid/new.bin\",\"dir\":\"%s\","
                       "\"name\":\"new.bin\",\"conns\":4,\"speed\":1234567,\"avg\":1000000,\"eta\":4321,"
                       "\"state\":\"running\",\"size\":10000000,\"done\":2000000}]}\n", dldir);
            fclose(f);
        }
        sleep_ms(1700);
        speed = 0;
        eta = -1;
        jb_init(&b);
        jb_printf(&b, "{");
        dl_state_json(&b);
        jb_printf(&b, "}");
        arr = json_get(b.buf, "downloads");
        for (const char *q = arr ? json_next(arr, &item) : NULL; q; q = json_next(q, &item))
            if ((int)json_num(item, "id", 0) == 2) {
                speed = json_num(item, "speed", 0);
                eta = (long long)json_num(item, "eta", -1);
            }
        check(speed == 1234567 && eta == 4321, "passive: the daemon's speed and time left are shown as they are");
        jb_free(&b);
        dl_stop();
    }

    return g_failures ? 1 : (printf("test_dl_passive: %d checks, 0 failures\n", g_checks), 0);
}
