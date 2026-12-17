#include "auto.h"
#include "json.h"
#include "pkg.h"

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
    printf("test_auto: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0;
}
