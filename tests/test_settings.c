/* Settings, on a temporary folder */
#include "fs.h"
#include "json.h"
#include "log.h"
#include "settings.h"
#include "history.h"
#include "exhistory.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_checks, g_failures;
static char g_root[256];

static void check(int ok, const char *what)
{
    g_checks++;
    if (!ok) {
        g_failures++;
        printf("FAIL: %s\n", what);
    }
}

static int settings_say(const char *text)
{
    jb_t b;
    jb_init(&b);
    settings_json(&b);
    int found = strstr(b.buf, text) != NULL;
    jb_free(&b);
    return found;
}

static void test_settings_survive_a_restart_and_follow_folders(void)
{
    /* arrange */
    char a[400], sub[500], moved[500], err[200], want[600];
    snprintf(a, sizeof(a), "%s/games", g_root);
    snprintf(sub, sizeof(sub), "%s/in", a);
    mkdir(a, 0777);
    mkdir(sub, 0777);
    settings_init(g_root);
    /* act */
    settings_set_limit(5 * 1024 * 1024);
    int ok = settings_favorite(a, 1, err, sizeof(err)) && settings_favorite(sub, 1, err, sizeof(err)) && settings_favorite(a, 1, err, sizeof(err));
    settings_init(g_root);
    /* assert */
    check(ok && settings_limit() == 5 * 1024 * 1024, "the limit survives a restart");
    snprintf(want, sizeof(want), "[\"%s\",\"%s\"]", a, sub);
    check(settings_say(want), "favourites survive a restart, each once");
    check(!settings_favorite("/etc", 1, err, sizeof(err)), "a folder outside the drives is refused");
    snprintf(moved, sizeof(moved), "%s/moved", g_root);
    settings_path_changed(a, moved);
    snprintf(want, sizeof(want), "[\"%s\",\"%s/in\"]", moved, moved);
    check(settings_say(want), "favourites follow a move");
    char near[500];
    snprintf(near, sizeof(near), "%s/mov", g_root);
    settings_path_changed(near, NULL);
    check(settings_say(want), "another folder whose name starts the same changes nothing");
    settings_path_changed(moved, NULL);
    check(settings_say("\"favorites\":[]"), "favourites of a deleted folder go");
    settings_set_limit(0);
    check(settings_limit() == 0, "the limit is taken off");
}

static void test_guard_and_code(void)
{
    char code[8], code2[8];
    jb_t b;
    settings_init(g_root);
    settings_code(code, sizeof(code));
    check(strlen(code) == 4 && strspn(code, "0123456789") == 4, "code: 4 digits");
    check(!settings_guard_on() && settings_code_ok(NULL), "guard off by default (0.0.159): nobody is asked for the code");
    settings_set_guard(1);
    check(settings_guard_on() && settings_code_ok(code) && !settings_code_ok("abcd") && !settings_code_ok(NULL), "guard turned on: only the code passes");
    settings_code(code2, sizeof(code2));
    check(!strcmp(code, code2), "code: the same one until the app restarts");
    for (int i = 0; i < 4; i++) settings_code_ok("same");
    settings_code(code2, sizeof(code2));
    check(!strcmp(code, code2), "code: one old code sent again and again counts once");
    char bad[8];
    for (int i = 0; i < 5; i++) { snprintf(bad, sizeof(bad), "w%03d", i); settings_code_ok(bad); }
    settings_code(code2, sizeof(code2));
    check(strlen(code2) == 4, "code: still 4 digits after 5 different wrong tries (a new one)");
    jb_init(&b);
    settings_json(&b);
    check(b.buf && strstr(b.buf, "\"guard\":true") && !strstr(b.buf, code2), "state says the guard is on, never the code");
    jb_free(&b);
    settings_set_guard(0);
    check(!settings_guard_on() && settings_code_ok("anything"), "guard off: everything passes");
    settings_init(g_root);
    check(!settings_guard_on(), "guard off survives a restart");
    settings_set_guard(1);
    check(settings_guard_on(), "guard on again");
}

static void test_verify_default(void)
{
    char f[400];
    snprintf(f, sizeof(f), "%s/settings.json", g_root);
    remove(f);
    settings_init(g_root);
    check(settings_verify_certs(), "certificates are checked by default");
    FILE *o = fopen(f, "w");
    if (o) { fputs("{\"verify\":false}", o); fclose(o); }
    settings_init(g_root);
    check(settings_verify_certs(), "the old saved default (0.16.7) does not turn the check off");
    settings_set_verify_certs(0);
    settings_init(g_root);
    check(!settings_verify_certs(), "a choice to turn it off survives a restart");
}

/* 0.16.46: the trash is off by default, and the "trash":true every older version saved by default is not a choice */
static void test_trash_default(void)
{
    char f[400];
    snprintf(f, sizeof(f), "%s/settings.json", g_root);
    remove(f);
    settings_init(g_root);
    check(!settings_trash_on(), "deleting removes for good by default");
    FILE *o = fopen(f, "w");
    if (o) { fputs("{\"trash\":true,\"verify\":true,\"verify_v\":2}", o); fclose(o); }
    settings_init(g_root);
    check(!settings_trash_on(), "the old saved default (up to 0.16.45) does not turn the trash on");
    o = fopen(f, "w");
    if (o) { fputs("{\"trash\":true,\"trash_v\":2}", o); fclose(o); }
    settings_init(g_root);
    check(settings_trash_on(), "a choice to use the trash survives a restart");
    settings_apply("{\"trash\":false}");
    settings_init(g_root);
    check(!settings_trash_on(), "turning it off again survives a restart");
}

/* 0.16.30: the app and the daemon share settings.json/history.json/extractions.json; each picks up what the
 * other wrote (content fingerprint), and does not re-read its own writes */
static void write_text(const char *path, const char *text)
{
    char tmp[600];
    snprintf(tmp, sizeof(tmp), "%s.other", path);
    FILE *f = fopen(tmp, "wb");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
    if (rename(tmp, path) != 0) check(0, "rename");
}

static void test_shared_files_follow_the_other_process(void)
{
    char dir[400], file[500];
    snprintf(dir, sizeof(dir), "%s/shared", g_root);
    mkdir(dir, 0777);
    /* settings: the app (page) changes the limit, the daemon sees it at its next refresh */
    settings_init(dir);
    settings_set_limit(1000000);
    check(settings_refresh() == 0, "shared: own write is not re-read");
    snprintf(file, sizeof(file), "%s/settings.json", dir);
    write_text(file, "{\"limit\":2000000,\"favorites\":[],\"parallel\":3,\"verify\":true,\"verify_v\":2}");
    check(settings_refresh() == 1, "shared: a write by the other process is noticed");
    check(settings_limit() == 2000000 && settings_parallel() == 3, "shared: the new limit and parallel apply");
    check(settings_refresh() == 0, "shared: noticed once");
    /* same size, same second: still noticed (content, not mtime/size) */
    write_text(file, "{\"limit\":3000000,\"favorites\":[],\"parallel\":3,\"verify\":true,\"verify_v\":2}");
    check(settings_refresh() == 1 && settings_limit() == 3000000, "shared: same-size rewrite noticed");
    /* history: the daemon marks a file deleted, the app's list follows */
    history_init(dir);
    history_add(7, "game.pkg", "/mnt/usb0/game.pkg", 10, 1);
    snprintf(file, sizeof(file), "%s/history.json", dir);
    write_text(file, "{\"history\":[{\"id\":7,\"name\":\"game.pkg\",\"path\":\"/mnt/usb0/game.pkg\",\"size\":10,\"time\":5,\"state\":\"deleted\"}]}");
    jb_t b;
    jb_init(&b);
    history_json(&b);
    check(b.buf && strstr(b.buf, "\"state\":\"deleted\""), "shared: history follows the daemon's delete");
    jb_free(&b);
    /* and "forget" in one process is not undone by the other's next write */
    write_text(file, "{\"history\":[]}");
    history_add(8, "next.pkg", "/data/pkg/next.pkg", 10, 1);
    jb_init(&b);
    history_json(&b);
    check(b.buf && !strstr(b.buf, "\"id\":7") && strstr(b.buf, "\"id\":8"), "shared: a forgotten record stays forgotten");
    jb_free(&b);
    /* extraction history: the daemon's record reaches the app */
    exhist_init(dir);
    snprintf(file, sizeof(file), "%s/extractions.json", dir);
    write_text(file, "{\"extractions\":[{\"id\":3,\"time\":9,\"state\":\"done\",\"name\":\"a.rar\",\"out\":\"/mnt/usb0/a\",\"pkgs\":[]}]}");
    jb_init(&b);
    exhist_json(&b);
    check(b.buf && strstr(b.buf, "a.rar"), "shared: extraction history follows the daemon");
    jb_free(&b);
}

int main(void)
{
    char tmpl[] = "/tmp/ps5dm_settings_XXXXXX", logp[300], cmd[300];
    if (!mkdtemp(tmpl)) return 1;
    snprintf(g_root, sizeof(g_root), "%s", tmpl);
    snprintf(logp, sizeof(logp), "%s/log.txt", g_root);
    log_init(logp);
    const char *roots[] = { g_root };
    fs_set_roots(roots, 1);
    test_settings_survive_a_restart_and_follow_folders();
    test_guard_and_code();
    test_verify_default();
    test_trash_default();
    test_shared_files_follow_the_other_process();
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", g_root);
    if (system(cmd) != 0) printf("cleanup failed\n");
    printf("test_settings: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0;
}
