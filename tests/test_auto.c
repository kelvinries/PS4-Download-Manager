#include "auto.h"
#include "extract.h"
#include "fs.h"
#include "json.h"
#include "pkg.h"

#include <sys/stat.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

static void test_auto_kind_tells_pkgs_archives_and_the_rest(void)
{
    check(auto_kind("Game.pkg") == AUTO_PKG && auto_kind("GAME.PKG") == AUTO_PKG, "pkg");
    const char *arc[] = {"a.zip", "a.7z", "a.rar", "a.part2.rar", "a.7z.001", "a.zip.003", "a.z01", "a.tar.gz", "a.tgz", "a.tar.xz", "a.XZ"};
    for (size_t i = 0; i < sizeof(arc) / sizeof(arc[0]); i++) check(auto_kind(arc[i]) == AUTO_ARCHIVE, arc[i]);
    const char *other[] = {"a.iso", "a.exe", "a.bin", "zip", "a.pkg.part", "a.001"};
    for (size_t i = 0; i < sizeof(other) / sizeof(other[0]); i++) check(auto_kind(other[i]) == AUTO_OTHER, other[i]);
}

static void test_auto_set_key_is_the_same_for_every_part(void)
{
    char a[256], b[256];
    struct { const char *x, *y; } same[] = {
        {"Game.part1.rar", "Game.part12.rar"}, {"Game.7z.001", "Game.7z.002"}, {"Game.z01", "Game.zip"},
        {"Game.zip.001", "Game.zip"}, {"Game.tar.gz", "Game.rar"},
    };
    for (size_t i = 0; i < sizeof(same) / sizeof(same[0]); i++) {
        auto_set_key(same[i].x, a, sizeof(a));
        auto_set_key(same[i].y, b, sizeof(b));
        check(!strcmp(a, "Game") && !strcmp(b, "Game"), same[i].x);
    }
    auto_set_key("Other.part1.rar", a, sizeof(a));
    check(!strcmp(a, "Other"), "another archive has another key");
    auto_set_key("My.party.rar", a, sizeof(a));
    check(!strcmp(a, "My.party"), "a name with .party is not a part");
}

static void test_auto_category_rank_games_then_updates_then_dlc(void)
{
    check(auto_category_rank("gd") < auto_category_rank("gp") && auto_category_rank("gp") < auto_category_rank("ac") &&
              auto_category_rank("ac") < auto_category_rank("xx"),
          "gd < gp < ac < others");
}

/* A minimal PKG: the CNT header, one entry (param.sfo, id 0x1000) and an SFO with TITLE_ID and CATEGORY */
static void put_be32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24), p[1] = (unsigned char)(v >> 16), p[2] = (unsigned char)(v >> 8), p[3] = (unsigned char)v;
}
static void put_le32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v, p[1] = (unsigned char)(v >> 8), p[2] = (unsigned char)(v >> 16), p[3] = (unsigned char)(v >> 24);
}

static void make_pkg(const char *path, const char *tid, const char *cat)
{
    unsigned char f[0x200];
    memset(f, 0, sizeof(f));
    put_be32(f, 0x7F434E54u);
    put_be32(f + 0x10, 1);     /* entries */
    put_be32(f + 0x18, 0x20);  /* table */
    put_be32(f + 0x20, 0x1000);
    put_be32(f + 0x30, 0x40);  /* sfo offset */
    unsigned char *s = f + 0x40;
    const char keys[] = "CATEGORY\0TITLE_ID\0";
    uint32_t ktbl = 0x14 + 2 * 0x10, dtbl = ktbl + (uint32_t)sizeof(keys);
    put_be32(f + 0x34, dtbl + 32);  /* sfo size */
    put_le32(s, 0x46535000u);
    put_le32(s + 0x08, ktbl);
    put_le32(s + 0x0C, dtbl);
    put_le32(s + 0x10, 2);
    s[0x14] = 0, put_le32(s + 0x14 + 4, 3), put_le32(s + 0x14 + 0x0C, 0);
    s[0x24] = 9, put_le32(s + 0x24 + 4, 10), put_le32(s + 0x24 + 0x0C, 4);
    memcpy(s + ktbl, keys, sizeof(keys));
    memcpy(s + dtbl, cat, strlen(cat) + 1);
    memcpy(s + dtbl + 4, tid, strlen(tid) + 1);
    FILE *o = fopen(path, "wb");
    if (o) {
        fwrite(f, 1, sizeof(f), o);
        fclose(o);
    }
}

static char g_got[8][512];
static int g_ngot;
static int fake_install(const char *json)
{
    if (g_ngot < 8) snprintf(g_got[g_ngot++], sizeof(g_got[0]), "%s", json);
    return 1;
}
static int fake_busy(void) { return 0; }

static void test_auto_installs_games_first_and_never_this_app(void)
{
    /* arrange */
    char dir[] = "/tmp/ps4dm_auto_XXXXXX", p[5][300];
    if (!mkdtemp(dir)) {
        check(0, "temp folder");
        return;
    }
    const char *names[] = {"dlc.pkg", "update.pkg", "game.pkg", "self.pkg", "junk.pkg"};
    const char *tids[] = {"CUSA00001", "CUSA00001", "CUSA00001", "BREW00084", ""};
    const char *cats[] = {"ac", "gp", "gd", "gd", ""};
    for (int i = 0; i < 5; i++) {
        snprintf(p[i], sizeof(p[i]), "%s/%s", dir, names[i]);
        if (i < 4) make_pkg(p[i], tids[i], cats[i]);
        else {
            FILE *o = fopen(p[i], "wb");
            if (o) fputs("not a pkg", o), fclose(o);
        }
    }
    auto_init(fake_install, fake_busy, "BREW00084");
    /* act: they finish DLC first, the game last */
    for (int i = 0; i < 5; i++) auto_on_download(p[i], "", 0);
    for (int i = 0; i < 10; i++) auto_tick();
    /* assert */
    check(g_ngot == 3, "three installs: not this app, not a broken pkg");
    check(g_ngot == 3 && strstr(g_got[0], "game.pkg") && strstr(g_got[1], "update.pkg") && strstr(g_got[2], "dlc.pkg"),
          "the game, then its update, then the DLC");
    check(g_ngot > 0 && !strncmp(g_got[0], "{\"cmd\":\"install\",\"path\":\"", 25), "the install command");
    check(!auto_is_active(), "nothing left waiting");
    for (int i = 0; i < 5; i++) unlink(p[i]);
    rmdir(dir);
}

/* 0.16.58: the smart install queue */
static void test_auto_ver_cmp_compares_numbers(void)
{
    check(auto_ver_cmp("01.05", "01.10") < 0, "ver: 01.05 before 01.10");
    check(auto_ver_cmp("1.10", "01.09") > 0, "ver: 1.10 after 01.09 (numbers, not text)");
    check(auto_ver_cmp("02.00", "2.00") == 0, "ver: 02.00 is 2.00");
    check(auto_ver_cmp("1.00", "1.00.1") < 0 && auto_ver_cmp("", "1.00") < 0, "ver: a longer one, an empty one");
}

static void test_auto_queue_place_puts_each_game_in_order(void)
{
    /* arrange: a DLC of A, a game B, an update 1.05 of A */
    auto_qkey_t q[6] = { { "CUSA00001", 2, "" }, { "CUSA00002", 0, "" }, { "CUSA00001", 1, "01.05" } };
    int n = 3;
    /* act + assert */
    auto_qkey_t base = { "CUSA00001", 0, "01.00" }, upd = { "CUSA00001", 1, "01.02" }, other = { "CUSA00003", 2, "" }, unk = { "", 3, "" };
    check(auto_queue_place(q, n, &base) == 0, "queue: game A goes before its DLC and update");
    check(auto_queue_place(q, n, &upd) == 0, "queue: update 1.02 goes before A's DLC (first of A after it)");
    auto_qkey_t q2[3] = { { "CUSA00001", 1, "01.05" }, { "CUSA00001", 2, "" } };
    check(auto_queue_place(q2, 2, &upd) == 0, "queue: update 1.02 before update 1.05");
    check(auto_queue_place(q, n, &other) == n && auto_queue_place(q, n, &unk) == n, "queue: another game, an unknown one: at the end");
}

static int g_tid_pending;
static int fake_pending(const char *tid) { return g_tid_pending && !strcmp(tid, "CUSA00009"); }

static int g_arc_pending;
static int fake_arc(void) { return g_arc_pending; }

/* 0.16.59: a renamed archive can hold the game: an update waits while any archive marked "extract and install" downloads */
static void test_auto_update_waits_for_any_archive_on_its_way(void)
{
    /* arrange */
    char dir[] = "/tmp/ps4dm_auto_XXXXXX", upd[300];
    if (!mkdtemp(dir)) {
        check(0, "temp folder");
        return;
    }
    snprintf(upd, sizeof(upd), "%s/upd7.pkg", dir);
    make_pkg(upd, "CUSA00007", "gp");
    g_ngot = 0;
    g_arc_pending = 1;
    auto_init(fake_install, fake_busy, "BREW00084");
    auto_set_pending_check(NULL);
    auto_set_pending_archive_check(fake_arc);
    /* act */
    auto_on_download(upd, "", 0);
    for (int i = 0; i < 5; i++) auto_tick();
    int while_archive = g_ngot;
    g_arc_pending = 0;
    for (int i = 0; i < 5; i++) auto_tick();
    /* assert */
    check(while_archive == 0, "smart queue: an update waits while an archive to extract still downloads");
    check(g_ngot == 1 && strstr(g_got[0], "upd7.pkg"), "smart queue: the update goes once no archive is on its way");
    auto_set_pending_archive_check(NULL);
    unlink(upd), rmdir(dir);
}

/* 0.16.59: an archive marked "extract and install" that needs a password the user did not give: it stays as "waits for
 * its password", the update of its game waits, and an extraction by hand with the password goes on -- the game first,
 * then the update */
static void test_auto_archive_waits_for_its_password_and_holds_the_update(void)
{
    /* arrange */
    char dir[] = "/tmp/ps4dm_auto_XXXXXX", base[300], upd[300], zipf[300], cmd[1200], err[192] = "";
    if (!mkdtemp(dir)) {
        check(0, "temp folder");
        return;
    }
    snprintf(base, sizeof(base), "%s/base8.pkg", dir);
    snprintf(upd, sizeof(upd), "%s/upd8.pkg", dir);
    snprintf(zipf, sizeof(zipf), "%s/game8.zip", dir);
    make_pkg(base, "CUSA00008", "gd");
    snprintf(cmd, sizeof(cmd), "cd '%s' && zip -q -P secret game8.zip base8.pkg && rm base8.pkg", dir);
    if (system(cmd) != 0) {
        printf("(zip not found: the password-wait checks are skipped)\n");
        return;
    }
    make_pkg(upd, "CUSA00008", "gp");
    g_ngot = 0;
    auto_init(fake_install, fake_busy, "BREW00084");
    auto_set_pending_check(NULL);
    auto_set_pending_archive_check(NULL);
    extract_set_done_hook(auto_on_extracted);
    auto_set_state_dir(dir);
    const char *roots[] = { dir };
    fs_set_roots(roots, 1);
    char pwf[320], pw_during[600] = "", pw_after[600] = "";
    snprintf(pwf, sizeof(pwf), "%s/needpw.json", dir);
    /* act: the archive downloads with no password, its extraction asks for one; then the update downloads */
    auto_on_download(zipf, "", 0);
    for (int i = 0; i < 60; i++) {
        auto_tick();
        usleep(50000);
    }
    auto_on_download(upd, "", 0);
    for (int i = 0; i < 10; i++) auto_tick();
    int while_locked = g_ngot;
    int still = auto_is_active();
    FILE *pf = fopen(pwf, "r");
    if (pf) { size_t k = fread(pw_during, 1, sizeof(pw_during) - 1, pf); pw_during[k] = 0; fclose(pf); }
    /* the user extracts it by hand in Files, with the password */
    int started = extract_start(zipf, dir, "secret", 1, 0, err, sizeof(err));
    for (int i = 0; i < 60 && fs_job_running(); i++) usleep(50000);
    for (int i = 0; i < 10; i++) auto_tick();
    pf = fopen(pwf, "r");
    if (pf) { size_t k = fread(pw_after, 1, sizeof(pw_after) - 1, pf); pw_after[k] = 0; fclose(pf); }
    /* assert */
    check(strstr(pw_during, "game8.zip") != NULL, "password: needpw.json lists the archive for the page and the TV");
    check(strstr(pw_after, "\"items\":[]") != NULL, "password: needpw.json is empty again once it was extracted");
    check(while_locked == 0, "password: the update waits while its game's archive waits for its password");
    check(still, "password: the update is still in the queue");
    check(started, "password: the extraction by hand starts");
    check(g_ngot == 2 && strstr(g_got[0], "base8.pkg") && strstr(g_got[1], "upd8.pkg"),
          "password: after the extraction by hand, the game is installed first, then the update");
    extract_set_done_hook(NULL);
    auto_set_state_dir("");
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
    if (system(cmd)) {}
}

/* 0.0.107: "delete after" -- the archive is gone when the extraction ends, and the daemon's loop looks right then */
static void tick_then_extracted(int ok, const char *archive, const char *out)
{
    auto_tick();
    auto_on_extracted(ok, archive, out);
}

static void test_auto_archive_deleted_after_extraction_still_installs(void)
{
    char dir[] = "/tmp/ps4dm_autoXXXXXX", upd[320], zipf[320], cmd[1400], err[192] = "";
    struct stat st;
    if (!mkdtemp(dir)) {
        check(0, "temp folder");
        return;
    }
    snprintf(upd, sizeof(upd), "%s/upd11.pkg", dir);
    snprintf(zipf, sizeof(zipf), "%s/upd11.zip", dir);
    make_pkg(upd, "CUSA00011", "gp");
    snprintf(cmd, sizeof(cmd), "cd '%s' && zip -q -P secret upd11.zip upd11.pkg && rm upd11.pkg", dir);
    if (system(cmd) != 0) return;
    g_ngot = 0;
    auto_init(fake_install, fake_busy, "BREW00084");
    auto_set_pending_check(NULL);
    auto_set_pending_archive_check(NULL);
    extract_set_done_hook(tick_then_extracted);
    const char *roots[] = { dir };
    fs_set_roots(roots, 1);
    auto_on_download(zipf, "", 0);
    for (int i = 0; i < 60; i++) {
        auto_tick();
        usleep(50000);
    }
    int started = extract_start(zipf, dir, "secret", 1, 1, err, sizeof(err));
    for (int i = 0; i < 60 && fs_job_running(); i++) usleep(50000);
    for (int i = 0; i < 10; i++) auto_tick();
    check(started && stat(zipf, &st) != 0, "delete after: the archive is deleted");
    check(g_ngot == 1 && strstr(g_got[0], "upd11.pkg"), "delete after: its PKG is installed all the same");
    extract_set_done_hook(NULL);
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
    if (system(cmd)) {}
}

/* 0.0.104: extracted by hand straight into a folder that has other PKGs (the drive's root): only what came out of the
 * archive is installed, under the name it got there */
static void test_auto_by_hand_without_a_folder_installs_only_what_came_out(void)
{
    char dir[] = "/tmp/ps4dm_autoXXXXXX", base[320], other[320], zipf[320], cmd[1400], err[192] = "";
    if (!mkdtemp(dir)) {
        check(0, "temp folder");
        return;
    }
    snprintf(base, sizeof(base), "%s/base9.pkg", dir);
    snprintf(other, sizeof(other), "%s/other9.pkg", dir);
    snprintf(zipf, sizeof(zipf), "%s/game9.zip", dir);
    make_pkg(base, "CUSA00009", "gd");
    snprintf(cmd, sizeof(cmd), "cd '%s' && zip -q -P secret game9.zip base9.pkg", dir);
    if (system(cmd) != 0) return;
    make_pkg(other, "CUSA00010", "gd");
    g_ngot = 0;
    auto_init(fake_install, fake_busy, "BREW00084");
    auto_set_pending_check(NULL);
    auto_set_pending_archive_check(NULL);
    extract_set_done_hook(auto_on_extracted);
    const char *roots[] = { dir };
    fs_set_roots(roots, 1);
    auto_on_download(zipf, "", 0);
    for (int i = 0; i < 60; i++) {
        auto_tick();
        usleep(50000);
    }
    int started = extract_start(zipf, dir, "secret", 0, 0, err, sizeof(err));
    for (int i = 0; i < 60 && fs_job_running(); i++) usleep(50000);
    for (int i = 0; i < 10; i++) auto_tick();
    check(started, "no folder: the extraction by hand starts");
    check(g_ngot == 1 && strstr(g_got[0], "base9 (1).pkg"),
          "no folder: only the PKG that came out is installed, not the others in the folder");
    extract_set_done_hook(NULL);
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
    if (system(cmd)) {}
}

/* 0.16.59: the game's download is paused or failed (2): its update waits; once that game is installed (from another link
 * or by hand), it goes */
static int g_stalled;
static int fake_stalled(const char *tid) { return g_stalled && !strcmp(tid, "CUSA00011") ? 2 : 0; }
static void test_auto_update_waits_for_a_paused_game_until_it_is_installed(void)
{
    /* arrange */
    char dir[] = "/tmp/ps4dm_auto_XXXXXX", upd[300];
    if (!mkdtemp(dir)) {
        check(0, "temp folder");
        return;
    }
    snprintf(upd, sizeof(upd), "%s/upd11.pkg", dir);
    make_pkg(upd, "CUSA00011", "gp");
    g_ngot = 0;
    g_stalled = 1;
    auto_init(fake_install, fake_busy, "BREW00084");
    auto_set_pending_check(fake_stalled);
    auto_set_pending_archive_check(NULL);
    /* act */
    auto_on_download(upd, "", 0);
    for (int i = 0; i < 5; i++) auto_tick();
    int while_paused = g_ngot;
    auto_note_game_installed("CUSA00011");
    for (int i = 0; i < 5; i++) auto_tick();
    /* assert */
    check(while_paused == 0, "smart queue: an update waits while its game's download is paused or failed");
    check(g_ngot == 1 && strstr(g_got[0], "upd11.pkg"), "smart queue: once that game is installed, the update goes");
    auto_set_pending_check(NULL);
    g_stalled = 0;
    unlink(upd), rmdir(dir);
}

static void test_auto_update_waits_for_its_game_still_downloading(void)
{
    /* arrange */
    char dir[] = "/tmp/ps4dm_auto_XXXXXX", dlc[300], other[300];
    if (!mkdtemp(dir)) {
        check(0, "temp folder");
        return;
    }
    snprintf(dlc, sizeof(dlc), "%s/dlc9.pkg", dir);
    snprintf(other, sizeof(other), "%s/game8.pkg", dir);
    make_pkg(dlc, "CUSA00009", "ac");
    make_pkg(other, "CUSA00008", "gd");
    g_ngot = 0;
    g_tid_pending = 1;
    auto_init(fake_install, fake_busy, "BREW00084");
    auto_set_pending_check(fake_pending);
    auto_set_pending_archive_check(NULL);
    /* act: the DLC of a game still downloading, then another game */
    auto_on_download(dlc, "", 0);
    auto_on_download(other, "", 0);
    for (int i = 0; i < 5; i++) auto_tick();
    int while_downloading = g_ngot;
    int other_first = g_ngot == 1 && strstr(g_got[0], "game8.pkg") != NULL;
    g_tid_pending = 0; /* its game finished downloading */
    for (int i = 0; i < 5; i++) auto_tick();
    /* assert */
    check(while_downloading == 1 && other_first, "smart queue: the DLC waits while its game downloads; another game goes");
    check(g_ngot == 2 && strstr(g_got[1], "dlc9.pkg"), "smart queue: the DLC goes once its game is no longer on its way");
    check(!auto_is_active(), "smart queue: nothing left waiting");
    auto_set_pending_check(NULL);
    unlink(dlc), unlink(other), rmdir(dir);
}

/* 0.16.26: a PKG with TITLE + TITLE_ID and an icon0.png entry (0x1200): its icon is cached and named in the JSON */
static void make_pkg_with_icon(const char *path, int with_icon)
{
    unsigned char f[0x300];
    memset(f, 0, sizeof(f));
    put_be32(f, 0x7F434E54u);
    put_be32(f + 0x10, with_icon ? 2 : 1);
    put_be32(f + 0x18, 0x20);
    put_be32(f + 0x20, 0x1000);
    put_be32(f + 0x30, 0x80);
    const char keys[] = "TITLE\0TITLE_ID\0";
    uint32_t ktbl = 0x14 + 2 * 0x10, dtbl = ktbl + (uint32_t)sizeof(keys);
    put_be32(f + 0x34, dtbl + 48);
    unsigned char *s = f + 0x80;
    put_le32(s, 0x46535000u);
    put_le32(s + 0x08, ktbl);
    put_le32(s + 0x0C, dtbl);
    put_le32(s + 0x10, 2);
    s[0x14] = 0, put_le32(s + 0x14 + 4, 12), put_le32(s + 0x14 + 0x0C, 0);
    s[0x24] = 6, put_le32(s + 0x24 + 4, 10), put_le32(s + 0x24 + 0x0C, 16);
    memcpy(s + ktbl, keys, sizeof(keys));
    memcpy(s + dtbl, "Test Game", 10);
    memcpy(s + dtbl + 16, "TEST00001", 10);
    if (with_icon) {
        put_be32(f + 0x40, 0x1200);
        put_be32(f + 0x50, 0x200);
        put_be32(f + 0x54, 16);
        static const unsigned char png[16] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 1, 2, 3, 4, 5, 6, 7, 8 };
        memcpy(f + 0x200, png, 16);
    }
    FILE *o = fopen(path, "wb");
    if (o) {
        fwrite(f, 1, sizeof(f), o);
        fclose(o);
    }
}

static void test_pkg_icon_is_taken_out_and_cached(void)
{
    char dir[] = "/tmp/ps4dm_icon_XXXXXX", a[300], b2[300], got[64] = "", ic[400];
    if (!mkdtemp(dir)) {
        check(0, "temp folder");
        return;
    }
    pkg_init(dir);
    snprintf(a, sizeof(a), "%s/with.pkg", dir);
    snprintf(b2, sizeof(b2), "%s/without.pkg", dir);
    make_pkg_with_icon(a, 1);
    make_pkg_with_icon(b2, 0);
    jb_t b;
    jb_init(&b);
    pkg_meta_json(a, &b);
    const char *q = b.buf ? strstr(b.buf, "\"icon\":\"") : NULL;
    if (q) snprintf(got, sizeof(got), "%.20s", q + 8);
    check(strlen(got) == 20 && !strcmp(got + 16, ".png"), "icon: a 16-hex .png name");
    snprintf(ic, sizeof(ic), "%s/icons/%s", dir, got);
    FILE *f = fopen(ic, "rb");
    unsigned char buf[32];
    size_t n = f ? fread(buf, 1, sizeof(buf), f) : 0;
    if (f) fclose(f);
    check(n == 16 && buf[0] == 0x89 && buf[1] == 'P', "icon: the PNG is in the cache, whole");
    check(b.buf && strstr(b.buf, "\"name\":\"Test Game\"") && strstr(b.buf, "\"titleid\":\"TEST00001\""), "icon: title and title id still read");
    jb_free(&b);
    jb_init(&b);
    pkg_meta_json(b2, &b);
    check(b.buf && strstr(b.buf, "\"icon\":\"\""), "icon: a PKG without one says \"\"");
    jb_free(&b);
    char cmd[400];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
    if (system(cmd) != 0) { /* left in /tmp */ }
}

int main(void)
{
    test_pkg_icon_is_taken_out_and_cached();
    test_auto_kind_tells_pkgs_archives_and_the_rest();
    test_auto_set_key_is_the_same_for_every_part();
    test_auto_category_rank_games_then_updates_then_dlc();
    test_auto_installs_games_first_and_never_this_app();
    test_auto_ver_cmp_compares_numbers();
    test_auto_queue_place_puts_each_game_in_order();
    test_auto_update_waits_for_its_game_still_downloading();
    test_auto_update_waits_for_any_archive_on_its_way();
    test_auto_update_waits_for_a_paused_game_until_it_is_installed();
    test_auto_archive_waits_for_its_password_and_holds_the_update();
    test_auto_by_hand_without_a_folder_installs_only_what_came_out();
    test_auto_archive_deleted_after_extraction_still_installs();
    printf("test_auto: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0;
}
