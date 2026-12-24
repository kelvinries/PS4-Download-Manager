#define _GNU_SOURCE
/* The daemon side of the app <-> daemon protocol (daemon/README.md, "Etapa 3"): a process that
 * calls dl_daemon_mode() before dl_init() must, once active, (a) keep touching
 * state_dir/daemon.heartbeat so a passive app can tell it is alive, and (b) pick up every command
 * a passive app drops in state_dir/inbox/, apply it with the same dl_*() logic the app itself uses,
 * and delete the file -- all without needing the real network. This exercises that loop directly,
 * without going through a second, passive dl_init() (test_dl_passive.c already covers the passive
 * side's half of the protocol: what it writes). */

#include "dl.h"
#include "extract.h"
#include "version.h"
#include "fs.h"
#include "history.h"
#include "json.h"
#include "log.h"
#include "settings.h"
#include "util.h"

#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <fcntl.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks, g_failures;

static void check(int ok, const char *what)
{
    g_checks++;
    if (!ok) {
        g_failures++;
        printf("FAIL: %s\n", what);
    }
}

/* The daemon's "ask" handler (main.c's ask_apply, for folders) */
static int test_ask(const char *what, const char *path, jb_t *out)
{
    char err[192] = "";
    if (strcmp(what, "list")) return 0;
    if (!fs_list_json(path, out, err, sizeof(err))) {
        jb_free(out);
        jb_init(out);
        jb_printf(out, "{\"ok\":false,\"error\":");
        jb_str(out, err);
        jb_printf(out, "}");
    }
    return 1;
}

/* A stand-in extract handler: says "busy, keep it" the first time, "used up" after */
static int g_fake_calls;
static int fake_extract(const char *json)
{
    (void)json;
    return ++g_fake_calls >= 2;
}

static volatile int g_hold, g_hold_used;
static int hold_extract(const char *json)
{
    (void)json;
    if (g_hold) return 0;
    g_hold_used++;
    return 1;
}

static int wait_file(const char *path, int ms)
{
    struct stat st;
    for (int t = 0; t < ms; t += 100) {
        if (stat(path, &st) == 0) return 1;
        sleep_ms(100);
    }
    return 0;
}

static const char *slurp_small(const char *path)
{
    static char buf[4096];
    FILE *g = fopen(path, "rb");
    size_t k = g ? fread(buf, 1, sizeof(buf) - 1, g) : 0;
    buf[k] = 0;
    if (g) fclose(g);
    return buf;
}

static int file_is(const char *path, const char *text)
{
    char buf[256] = "";
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    buf[n] = 0;
    fclose(f);
    return !strcmp(buf, text);
}

static int inbox_count(const char *dir)
{
    DIR *dp = opendir(dir);
    if (!dp) return 0;
    int c = 0;
    struct dirent *e;
    while ((e = readdir(dp)) != NULL) {
        if (e->d_name[0] == '.') continue;
        c++;
    }
    closedir(dp);
    return c;
}

static void drop(const char *inbox, const char *name, const char *json)
{
    char path[600];
    snprintf(path, sizeof(path), "%s/%s", inbox, name);
    FILE *f = fopen(path, "wb");
    if (f) {
        fputs(json, f);
        fclose(f);
    }
}

/* Finds the download whose name is name in the live state and returns its id, or 0. If state is
 * given, also copies its "state" string there. */
static int find_by_name(const char *name, char *state, size_t staten)
{
    jb_t b;
    jb_init(&b);
    jb_printf(&b, "{");
    dl_state_json(&b);
    jb_printf(&b, "}");
    const char *arr = json_get(b.buf, "downloads");
    int id = 0;
    if (arr) {
        const char *item;
        for (const char *p = json_next(arr, &item); p; p = json_next(p, &item)) {
            char nm[256] = "";
            json_str(item, "name", nm, sizeof(nm));
            if (!strcmp(nm, name)) {
                id = (int)json_num(item, "id", 0);
                if (state) json_str(item, "state", state, staten);
                break;
            }
        }
    }
    jb_free(&b);
    return id;
}

/* Plays the part of an already-running old daemon for test_daemon_takeover() below: ticks
 * state_dir/daemon.heartbeat every 250ms exactly like the real sched_main() does, and reacts to a
 * takeover request file exactly like daemon/ps4dm-daemon/main.c's own watch loop does (that loop
 * lives in the standalone payload's main(), which this host test binary does not link in, so it has
 * to be faked here to exercise dl_init()'s daemon_request_takeover() path end to end). */
typedef struct {
    char state_dir[512];
    volatile int stop;
} hb_sim_t;

static void *hb_sim_thread(void *arg)
{
    hb_sim_t *s = (hb_sim_t *)arg;
    char hb[600], takeover[600];
    snprintf(hb, sizeof(hb), "%s/daemon.heartbeat", s->state_dir);
    snprintf(takeover, sizeof(takeover), "%s/daemon.takeover", s->state_dir);
    long long v = 1;
    while (!s->stop) {
        struct stat ts;
        if (stat(takeover, &ts) == 0) {
            unlink(takeover);
            break;
        }
        FILE *f = fopen(hb, "w");
        if (f) {
            fprintf(f, "%lld\n", v++);
            fclose(f);
        }
        sleep_ms(250);
    }
    return NULL;
}

int main(void)
{
    char root[] = "/tmp/ps4dm_daemon_XXXXXX";
    if (!mkdtemp(root)) {
        printf("mkdtemp failed\n");
        return 1;
    }
    char state[512], inbox[512], hb[512], dldir[512];
    snprintf(state, sizeof(state), "%s/state", root);
    snprintf(inbox, sizeof(inbox), "%s/inbox", state);
    snprintf(hb, sizeof(hb), "%s/daemon.heartbeat", state);
    snprintf(dldir, sizeof(dldir), "%s/downloads", root);
    mkdir(state, 0755);
    mkdir(dldir, 0755);
    log_init(NULL);
    const char *roots[] = { root };
    fs_set_roots(roots, 1);
    history_init(state);
    settings_init(state);
    /* Blocks the scheduler from ever starting anything (an hour-long schedule window, in UTC, that
     * never contains the current hour), so every check below is about the protocol, not a race
     * against a real download actually running: nothing here needs the network to reach a verdict. */
    {
        time_t now = time(NULL);
        struct tm tmv;
        gmtime_r(&now, &tmv);
        int h = tmv.tm_hour;
        char js[128];
        snprintf(js, sizeof(js), "{\"sched_on\":true,\"sched_from\":%d,\"sched_to\":%d,\"tz\":0}", (h + 1) % 24, (h + 2) % 24);
        settings_apply(js);
    }

    /* ---- takeover: a daemon starting up while another one's heartbeat already looks alive must ask
     * it to step down and become active itself, not just settle for passive forever like the app
     * would -- confirmed a real nuisance on hardware 08/12 (a loaded payload is never replaced by
     * GoldHEN, so without this every daemon update meant rebooting the whole console). ---- */
    hb_sim_t sim;
    snprintf(sim.state_dir, sizeof(sim.state_dir), "%s", state);
    sim.stop = 0;
    pthread_t sim_th;
    check(pthread_create(&sim_th, NULL, hb_sim_thread, &sim) == 0, "takeover: can start the stand-in old daemon");
    sleep_ms(600); /* a few real ticks, so its heartbeat genuinely looks alive, not just created */

    dl_daemon_mode();
    check(dl_init(state), "dl_init (daemon) starts");
    pthread_join(sim_th, NULL); /* it already stopped itself once it saw the takeover request */
    sim.stop = 1;

    {
        /* this process must now be the one actively touching the heartbeat -- not sitting passive
         * because the stand-in old daemon looked alive at the first check */
        char buf[64] = "";
        FILE *f = fopen(hb, "rb");
        if (f) {
            size_t n = fread(buf, 1, sizeof(buf) - 1, f);
            buf[n] = 0;
            fclose(f);
        }
        long long t1 = buf[0] ? atoll(buf) : -1;
        sleep_ms(600);
        buf[0] = 0;
        f = fopen(hb, "rb");
        if (f) {
            size_t n = fread(buf, 1, sizeof(buf) - 1, f);
            buf[n] = 0;
            fclose(f);
        }
        long long t2 = buf[0] ? atoll(buf) : -1;
        check(t2 > t1, "takeover: this daemon became active (its own heartbeat keeps moving)");
    }

    sleep_ms(400); /* at least one scheduler tick */
    struct stat hst;
    check(stat(hb, &hst) == 0, "the daemon touches daemon.heartbeat");
    time_t t1 = hst.st_mtime;
    sleep_ms(1100);
    check(stat(hb, &hst) == 0 && hst.st_mtime >= t1, "the heartbeat keeps advancing on its own");

    /* ---- "add", with a sha256 folded in, same as a passive dl_add()+dl_set_sha256() would write */
    {
        char json[800];
        snprintf(json, sizeof(json),
                 "{\"cmd\":\"add\",\"url\":\"http://example.invalid/d.bin\",\"dir\":\"%s\",\"name\":\"d.bin\","
                 "\"conns\":3,\"insecure\":0,\"sha256\":\"%s%s%s%s\"}",
                 dldir, "0123456789abcdef", "0123456789abcdef", "0123456789abcdef", "0123456789abcdef");
        char path[600];
        snprintf(path, sizeof(path), "%s/1-add.json", inbox);
        FILE *f = fopen(path, "wb");
        check(f != NULL, "can write a fake add command");
        if (f) {
            fputs(json, f);
            fclose(f);
        }
    }
    sleep_ms(400);
    check(inbox_count(inbox) == 0, "the daemon consumes and deletes the add command");
    char dstate[32] = "";
    int id = find_by_name("d.bin", dstate, sizeof(dstate));
    check(id > 0, "the queued download shows up with a real id");
    check(!strcmp(dstate, "queued"), "it starts out queued");

    /* ---- pause / resume ---- */
    {
        char json[64];
        snprintf(json, sizeof(json), "{\"cmd\":\"pause\",\"id\":%d}", id);
        drop(inbox, "2-pause.json", json);
    }
    sleep_ms(400);
    check(inbox_count(inbox) == 0, "the pause command is consumed");
    find_by_name("d.bin", dstate, sizeof(dstate));
    check(!strcmp(dstate, "paused"), "pause took effect");

    {
        char json[64];
        snprintf(json, sizeof(json), "{\"cmd\":\"resume\",\"id\":%d}", id);
        drop(inbox, "3-resume.json", json);
    }
    sleep_ms(400);
    find_by_name("d.bin", dstate, sizeof(dstate));
    check(!strcmp(dstate, "queued"), "resume took effect");

    /* ---- set_url ---- */
    {
        char json[64];
        snprintf(json, sizeof(json), "{\"cmd\":\"pause\",\"id\":%d}", id);
        drop(inbox, "4-pause.json", json);
    }
    sleep_ms(400);
    {
        char json[400];
        snprintf(json, sizeof(json), "{\"cmd\":\"set_url\",\"id\":%d,\"url\":\"http://example.invalid/e.bin\",\"open\":0}", id);
        drop(inbox, "5-set_url.json", json);
    }
    sleep_ms(400);
    check(inbox_count(inbox) == 0, "the set_url command is consumed");
    /* set_url puts it back in the queued state (not failed/paused), so dl_get_url() won't show it --
     * read the live state instead, which always carries the current url regardless of state. */
    {
        jb_t b;
        jb_init(&b);
        jb_printf(&b, "{");
        dl_state_json(&b);
        jb_printf(&b, "}");
        const char *arr = json_get(b.buf, "downloads");
        char got[300] = "";
        if (arr) {
            const char *item;
            for (const char *p = json_next(arr, &item); p; p = json_next(p, &item)) {
                if ((int)json_num(item, "id", 0) == id) {
                    json_str(item, "url", got, sizeof(got));
                    break;
                }
            }
        }
        check(!strcmp(got, "http://example.invalid/e.bin"), "set_url changed the link");
        jb_free(&b);
    }

    /* ---- remove ---- */
    {
        char json[64];
        snprintf(json, sizeof(json), "{\"cmd\":\"remove\",\"id\":%d}", id);
        drop(inbox, "6-remove.json", json);
    }
    sleep_ms(400);
    check(inbox_count(inbox) == 0, "the remove command is consumed");
    check(find_by_name("d.bin", NULL, 0) == 0, "the download is gone after remove");

    /* ---- extract (0.15.33, daemon/README.md item 9): a busy handler keeps the command for later ---- */
    dl_set_extract_handler(fake_extract);
    drop(inbox, "7-extract.json", "{\"cmd\":\"extract\",\"path\":\"x\",\"to\":\"y\",\"password\":\"\"}");
    sleep_ms(150);
    for (int t = 0; t < 20 && g_fake_calls < 1; t++) sleep_ms(50);
    check(g_fake_calls >= 1, "extract: the handler is called");
    for (int t = 0; t < 40 && g_fake_calls < 2; t++) sleep_ms(50);
    check(g_fake_calls >= 2, "extract: a command the handler kept is tried again on a later tick");
    sleep_ms(400);
    check(inbox_count(inbox) == 0, "extract: once used up, the command is deleted");

    /* ---- 0.0.107: two that wait for the same file job: said once each, and neither goes stale meanwhile ---- */
    {
        char json[200], lf[600];
        snprintf(lf, sizeof(lf), "%s/waits.txt", root);
        g_hold = 1;
        dl_set_extract_handler(hold_extract);
        fflush(stdout);
        int keep = dup(1), fd = open(lf, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        dup2(fd, 1);
        for (int k = 0; k < 2; k++) { /* 2 s from going stale */
            char fn[32];
            snprintf(fn, sizeof(fn), "7%c-extract.json", 'b' + k);
            snprintf(json, sizeof(json), "{\"cmd\":\"extract\",\"path\":\"x%d\",\"to\":\"y\",\"ts\":%lld}", k, (long long)time(NULL) - 298);
            drop(inbox, fn, json);
        }
        sleep_ms(4500);
        fflush(stdout);
        dup2(keep, 1);
        close(keep);
        close(fd);
        int said = 0, left = inbox_count(inbox);
        char line[600];
        FILE *f = fopen(lf, "r");
        while (f && fgets(line, sizeof(line), f)) said += strstr(line, "a relayed extraction waits") != NULL;
        if (f) fclose(f);
        check(said == 2, "extract: two waiting commands are logged once each");
        check(left == 2, "extract: neither is dropped as stale while it waits");
        g_hold = 0;
        for (int t = 0; t < 40 && g_hold_used < 2; t++) sleep_ms(50);
        check(g_hold_used == 2, "extract: both run once the job is over");
        sleep_ms(400);
    }

    /* ---- clear_log (0.16.59): the service empties its own log, deletes the .old, and goes on writing ---- */
    {
        char lp[600], old[620], buf[4096] = "";
        snprintf(lp, sizeof(lp), "%s/daemon.txt", state);
        snprintf(old, sizeof(old), "%s.old", lp);
        FILE *f = fopen(old, "wb");
        fputs("segredo", f);
        fclose(f);
        log_init(lp);
        log_line("segredo.pkg");
        drop(inbox, "7b-clear.json", "{\"cmd\":\"clear_log\"}");
        for (int i = 0; i < 100 && access(old, F_OK) == 0; i++) sleep_ms(50);
        sleep_ms(200);
        log_line("depois");
        f = fopen(lp, "rb");
        if (f) buf[fread(buf, 1, sizeof(buf) - 1, f)] = 0, fclose(f);
        check(access(old, F_OK) != 0 && f && !strstr(buf, "segredo"), "clear_log: the old text and the .old are gone");
        check(strstr(buf, "log cleared") && strstr(buf, "depois"), "clear_log: the service goes on writing");
        check(inbox_count(inbox) == 0, "clear_log: the command is consumed");
        log_close();
    }

    /* ---- extract, end to end: a real zip handed over through inbox/, extracted by this "daemon" ---- */
    fs_set_busy_check(dl_busy_path);
    dl_set_extract_handler(extract_apply_json);
    {
        char cmd[1400], src[600], plain[600], enc[600], out[700], json[1600], code[24], err[192];
        snprintf(src, sizeof(src), "%s/src", root);
        mkdir(src, 0755);
        snprintf(out, sizeof(out), "%s/hello.txt", src);
        FILE *f = fopen(out, "wb");
        if (f) {
            fputs("hello from the daemon", f);
            fclose(f);
        }
        snprintf(plain, sizeof(plain), "%s/plain.zip", dldir);
        snprintf(enc, sizeof(enc), "%s/enc.zip", dldir);
        snprintf(cmd, sizeof(cmd), "cd '%s' && zip -q '%s' hello.txt && zip -q -P secret '%s' hello.txt", src, plain, enc);
        if (system(cmd) != 0) {
            printf("(zip not found: the end-to-end extract checks are skipped)\n");
        } else {
            check(extract_check(plain, dldir, "", code, sizeof(code), err, sizeof(err)) == 1, "extract_check: a plain zip can be handed over");
            check(extract_check(enc, dldir, "", code, sizeof(code), err, sizeof(err)) == 0 && !strcmp(code, "need_password"),
                  "extract_check: an encrypted zip with no password asks for one");
            check(extract_check(enc, dldir, "secret", code, sizeof(code), err, sizeof(err)) == 1, "extract_check: with its password it goes");
            /* zip's own (ZipCrypto) check is one byte: a wrong password slips through 1 time in 256, so ask
             * that most of three wrong ones are caught rather than every one */
            int caught = 0;
            const char *bad[] = { "wrong", "Secret", "secret2" };
            for (int k = 0; k < 3; k++)
                caught += extract_check(enc, dldir, bad[k], code, sizeof(code), err, sizeof(err)) == 0 && !strcmp(code, "wrong_password");
            check(caught >= 2, "extract_check: a wrong password is caught before handing it over");
            check(extract_check("/nowhere/x.zip", dldir, "", code, sizeof(code), err, sizeof(err)) == 0 && !code[0],
                  "extract_check: a missing archive is refused (not a password question)");

            snprintf(json, sizeof(json), "{\"cmd\":\"extract\",\"path\":\"%s\",\"to\":\"%s\",\"password\":\"\",\"subfolder\":true,\"delete\":false}", plain, dldir);
            drop(inbox, "8-extract.json", json);
            snprintf(out, sizeof(out), "%s/plain/hello.txt", dldir);
            check(wait_file(out, 5000), "extract: the daemon extracts a relayed zip");
            check(file_is(out, "hello from the daemon"), "extract: with the right contents");

            /* 0.16.22: a relayed extraction carries the page's number; a password question and a refusal come
             * back under that number, so the page asks for the password / shows why */
            for (int t = 0; t < 50 && fs_job_running(); t++) sleep_ms(100);
            {
                jb_t jbx;
                snprintf(json, sizeof(json), "{\"cmd\":\"extract\",\"path\":\"%s\",\"to\":\"%s\",\"password\":\"\",\"subfolder\":true,\"delete\":false,\"tag\":4001}", enc, dldir);
                drop(inbox, "8b-extract.json", json);
                int seen = 0;
                for (int t = 0; t < 50 && !seen; t++) {
                    sleep_ms(100);
                    jb_init(&jbx);
                    fs_job_json(&jbx);
                    seen = jbx.buf && strstr(jbx.buf, "\"id\":4001") && strstr(jbx.buf, "\"state\":\"failed\"");
                    if (seen) check(strstr(jbx.buf, "need_password") != NULL, "extract: a relayed encrypted archive with no password asks for it, under the page's number");
                    jb_free(&jbx);
                }
                check(seen, "extract: the relayed job carries the page's number");
                snprintf(json, sizeof(json), "{\"cmd\":\"extract\",\"path\":\"%s/nao-existe.rar\",\"to\":\"%s\",\"password\":\"\",\"tag\":4002}", dldir, dldir);
                drop(inbox, "8c-extract.json", json);
                seen = 0;
                for (int t = 0; t < 50 && !seen; t++) {
                    sleep_ms(100);
                    jb_init(&jbx);
                    fs_job_json(&jbx);
                    seen = jbx.buf && strstr(jbx.buf, "\"id\":4002") && strstr(jbx.buf, "\"state\":\"failed\"") && strstr(jbx.buf, "\"op\":\"extract\"");
                    jb_free(&jbx);
                }
                check(seen, "extract: one that cannot start is reported failed under the page's number");
            }
            for (int t = 0; t < 50 && fs_job_running(); t++) sleep_ms(100);
            snprintf(json, sizeof(json), "{\"cmd\":\"extract\",\"path\":\"%s\",\"to\":\"%s\",\"password\":\"secret\",\"subfolder\":true,\"delete\":true}", enc, dldir);
            drop(inbox, "9-extract.json", json);
            snprintf(out, sizeof(out), "%s/enc/hello.txt", dldir);
            check(wait_file(out, 5000), "extract: a relayed password opens an encrypted zip");
            check(file_is(out, "hello from the daemon"), "extract: the encrypted one has the right contents too");
            struct stat st;
            for (int t = 0; t < 50 && stat(enc, &st) == 0; t++) sleep_ms(100);
            check(stat(enc, &st) != 0, "extract: \"delete after\" removes the archive once done");
            sleep_ms(300);
            check(inbox_count(inbox) == 0, "extract: both commands are consumed");
        }
    }

    /* ---- 0.16.13: copy/move/delete relayed by a passive app (the sandboxed app gets EPERM on files other
     * programs made, so the daemon does them), each job tagged with the number the page waits for ---- */
    {
        char json[2048], a[600], sub[600], moved[600], copied[600], jb[2048];
        struct stat st;
        snprintf(a, sizeof(a), "%s/fileop-a.bin", dldir);
        snprintf(sub, sizeof(sub), "%s/fileop-sub", dldir);
        snprintf(moved, sizeof(moved), "%s/fileop-a.bin", sub);
        snprintf(copied, sizeof(copied), "%s/fileop-a.bin", dldir);
        mkdir(sub, 0777);
        FILE *f = fopen(a, "wb");
        if (f) { fputs("fileop test", f); fclose(f); }
        for (int t = 0; t < 50 && fs_job_running(); t++) sleep_ms(100);

        snprintf(json, sizeof(json), "{\"cmd\":\"fileop\",\"op\":\"move\",\"tag\":1001,\"to\":\"%s\",\"paths\":[\"%s\"]}", sub, a);
        drop(inbox, "10-fileop.json", json);
        check(wait_file(moved, 5000), "fileop: the daemon moves a relayed file");
        for (int t = 0; t < 50 && fs_job_running(); t++) sleep_ms(100);
        check(stat(a, &st) != 0, "fileop: the moved file left its old folder");
        {
            jb_t b; jb_init(&b); fs_job_json(&b);
            snprintf(jb, sizeof(jb), "%s", b.buf ? b.buf : ""); jb_free(&b);
        }
        check(strstr(jb, "\"id\":1001") && strstr(jb, "\"state\":\"done\"") && strstr(jb, "\"op\":\"move\""), "fileop: the job carries the relayed number and ends done");

        snprintf(json, sizeof(json), "{\"cmd\":\"fileop\",\"op\":\"copy\",\"tag\":1002,\"to\":\"%s\",\"paths\":[\"%s\"]}", dldir, moved);
        drop(inbox, "11-fileop.json", json);
        check(wait_file(copied, 5000) && file_is(copied, "fileop test"), "fileop: the daemon copies a relayed file");
        for (int t = 0; t < 50 && fs_job_running(); t++) sleep_ms(100);

        snprintf(json, sizeof(json), "{\"cmd\":\"fileop\",\"op\":\"delete\",\"tag\":1003,\"paths\":[\"%s\",\"%s\"]}", copied, sub);
        drop(inbox, "12-fileop.json", json);
        for (int t = 0; t < 50 && (stat(sub, &st) == 0 || stat(copied, &st) == 0); t++) sleep_ms(100);
        check(stat(sub, &st) != 0 && stat(copied, &st) != 0, "fileop: the daemon deletes relayed files and folders");
        for (int t = 0; t < 50 && fs_job_running(); t++) sleep_ms(100);
        check(fs_job_ended_at() > 0, "fileop: a finished job tells when it ended (the daemon publishes it at once)");
        for (int t = 0; t < 50 && fs_job_running(); t++) sleep_ms(100);

        /* refused: a throwaway folder made for this test, outside the allowed drive. The page must get a
         * failed job with its number (not wait forever), and the file must still be there. */
        char outside[] = "/tmp/ps4dm_outside_XXXXXX", victim[600];
        if (mkdtemp(outside)) {
            snprintf(victim, sizeof(victim), "%s/keep.txt", outside);
            f = fopen(victim, "wb");
            if (f) { fputs("keep", f); fclose(f); }
            snprintf(json, sizeof(json), "{\"cmd\":\"fileop\",\"op\":\"delete\",\"tag\":1004,\"paths\":[\"%s\"]}", victim);
            drop(inbox, "13-fileop.json", json);
            sleep_ms(800);
            {
                jb_t b; jb_init(&b); fs_job_json(&b);
                snprintf(jb, sizeof(jb), "%s", b.buf ? b.buf : ""); jb_free(&b);
            }
            check(strstr(jb, "\"id\":1004") && strstr(jb, "\"state\":\"failed\"") && strstr(jb, "outside the allowed drives"),
                  "fileop: a path outside the drives is refused, with the reason and the number");
            check(stat(victim, &st) == 0, "fileop: and the file outside the drives is left alone");
            unlink(victim);
            rmdir(outside);
        }
        check(inbox_count(inbox) == 0, "fileop: every command is consumed");

        /* 0.16.23: the heartbeat carries the daemon's build, so an app with a newer one inside replaces it */
        {
            char hb[600];
            long long ht = 0;
            int hbuild = 0;
            snprintf(hb, sizeof(hb), "%s/daemon.heartbeat", state);
            const char *h = slurp_small(hb);
            check(h && sscanf(h, "%lld %d", &ht, &hbuild) == 2 && ht > 0 && hbuild == PSDM_BUILD,
                  "heartbeat: \"<time> <build>\" with this build's number");
        }

        /* 0.16.19: a relayed add the daemon refuses (a folder that is not there) is answered, so the page shows why */
        {
            char ans[600], gone[600];
            snprintf(gone, sizeof(gone), "%s/no-such-usb-folder", dldir);
            snprintf(ans, sizeof(ans), "%s/answers/add-3001.json", state);
            snprintf(json, sizeof(json), "{\"cmd\":\"add\",\"url\":\"http://127.0.0.1:1/x.bin\",\"dir\":\"%s\",\"name\":\"\",\"conns\":1,\"insecure\":0,\"tag\":3001}", gone);
            drop(inbox, "14b-add.json", json);
            for (int t = 0; t < 30 && stat(ans, &st) != 0; t++) sleep_ms(100);
            const char *a = slurp_small(ans);
            check(a && strstr(a, "\"tag\":3001") && strstr(a, "\"ok\":false") && !strstr(a, "\"error\":\"\""),
                  "add: the daemon answers a refused relayed add with the reason");
            unlink(ans);
        }

        /* rename and new folder: done at once, the answer goes to fsop.json with the same number */
        char fsop[600], newdir[600], ren_from[600], ren_to[600];
        snprintf(fsop, sizeof(fsop), "%s/fsop.json", state);
        snprintf(newdir, sizeof(newdir), "%s/fsop-new", dldir);
        snprintf(json, sizeof(json), "{\"cmd\":\"fsop\",\"op\":\"mkdir\",\"tag\":2001,\"path\":\"%s\"}", newdir);
        drop(inbox, "15-fsop.json", json);
        for (int t = 0; t < 30 && stat(newdir, &st) != 0; t++) sleep_ms(100);
        sleep_ms(200);
        check(stat(newdir, &st) == 0 && S_ISDIR(st.st_mode), "fsop: the daemon makes a relayed folder");
        check(file_is(fsop, "{\"tag\":2001,\"ok\":true,\"error\":\"\"}"), "fsop: and answers ok with the number");

        snprintf(ren_from, sizeof(ren_from), "%s/fsop-old.txt", dldir);
        snprintf(ren_to, sizeof(ren_to), "%s/fsop-renamed.txt", dldir);
        f = fopen(ren_from, "wb");
        if (f) { fputs("x", f); fclose(f); }
        snprintf(json, sizeof(json), "{\"cmd\":\"fsop\",\"op\":\"rename\",\"tag\":2002,\"path\":\"%s\",\"name\":\"fsop-renamed.txt\"}", ren_from);
        drop(inbox, "16-fsop.json", json);
        for (int t = 0; t < 30 && stat(ren_to, &st) != 0; t++) sleep_ms(100);
        sleep_ms(200);
        check(stat(ren_to, &st) == 0 && stat(ren_from, &st) != 0, "fsop: the daemon renames a relayed file");

        snprintf(json, sizeof(json), "{\"cmd\":\"fsop\",\"op\":\"rename\",\"tag\":2003,\"path\":\"%s\",\"name\":\"a/b\"}", ren_to);
        drop(inbox, "17-fsop.json", json);
        sleep_ms(800);
        {
            char *r = NULL; FILE *g = fopen(fsop, "rb"); char buf[512] = "";
            if (g) { size_t k = fread(buf, 1, sizeof(buf) - 1, g); buf[k] = 0; fclose(g); r = buf; }
            check(r && strstr(r, "\"tag\":2003") && strstr(r, "\"ok\":false") && strstr(r, "invalid name"), "fsop: a bad name is refused, with the reason");
        }
        check(stat(ren_to, &st) == 0, "fsop: and the file keeps its name");
        unlink(ren_to);
        rmdir(newdir);

        /* 0.16.14 "ask": the daemon reads a folder for the app (the USB drives are outside its sandbox) */
        dl_set_ask_handler(test_ask);
        char ans[600], seen[300];
        f = fopen(a, "wb");
        if (f) { fputs("x", f); fclose(f); }
        snprintf(json, sizeof(json), "{\"cmd\":\"ask\",\"what\":\"list\",\"tag\":3001,\"path\":\"%s\"}", dldir);
        drop(inbox, "18-ask.json", json);
        snprintf(ans, sizeof(ans), "%s/answers/3001.json", state);
        check(wait_file(ans, 3000), "ask: the daemon answers a folder listing");
        {
            FILE *g = fopen(ans, "rb"); char buf[4096] = "";
            if (g) { size_t k = fread(buf, 1, sizeof(buf) - 1, g); buf[k] = 0; fclose(g); }
            snprintf(seen, sizeof(seen), "\"name\":\"fileop-a.bin\"");
            check(strstr(buf, "\"entries\":[") && strstr(buf, seen), "ask: with the folder's files");
        }
        unlink(ans);
        unlink(a);
        drop(inbox, "19-ask.json", "{\"cmd\":\"ask\",\"what\":\"list\",\"tag\":3002,\"path\":\"/nowhere/at/all\"}");
        snprintf(ans, sizeof(ans), "%s/answers/3002.json", state);
        check(wait_file(ans, 3000) && strstr(slurp_small(ans), "\"ok\":false"), "ask: a folder outside the drives gets an error answer");
        unlink(ans);
    }

    /* ---- 0.16.32: the inbox drops stale commands, takes a flood a few at a time, skips huge files ---- */
    {
        char json[1200], ans[600];
        long long now = (long long)time(NULL);
        snprintf(json, sizeof(json), "{\"ts\":%lld,\"cmd\":\"ask\",\"what\":\"list\",\"tag\":3101,\"path\":\"%s\"}", now - 1000, dldir);
        drop(inbox, "20-stale.json", json);
        snprintf(json, sizeof(json), "{\"ts\":%lld,\"cmd\":\"ask\",\"what\":\"list\",\"tag\":3102,\"path\":\"%s\"}", now, dldir);
        drop(inbox, "21-fresh.json", json);
        snprintf(ans, sizeof(ans), "%s/answers/3102.json", state);
        check(wait_file(ans, 3000), "inbox: a fresh command (ts now) is applied");
        unlink(ans);
        snprintf(ans, sizeof(ans), "%s/answers/3101.json", state);
        sleep_ms(300);
        check(access(ans, F_OK) != 0, "inbox: a command 1000 s old is dropped, not applied");
        for (int i = 0; i < 40; i++) {
            char nm[32];
            snprintf(nm, sizeof(nm), "30-flood-%02d.json", i);
            drop(inbox, nm, "{\"cmd\":\"no_such_command\"}");
        }
        char big[600];
        snprintf(big, sizeof(big), "%s/31-big.json", inbox);
        FILE *g = fopen(big, "wb");
        if (g) {
            fputs("{\"cmd\":\"pause\",\"pad\":\"", g);
            for (int i = 0; i < 300 * 1024; i++) fputc('x', g);
            fputs("\"}", g);
            fclose(g);
        }
        for (int t = 0; t < 60 && inbox_count(inbox) > 0; t++) sleep_ms(100);
        check(inbox_count(inbox) == 0, "inbox: a flood of 40 and a 300 KB file are all used up, a few per pass");
    }

    dl_stop();
    fs_stop();
    printf("test_dl_daemon: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
