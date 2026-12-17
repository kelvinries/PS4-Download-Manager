#include "crypt.h"
#include "resolve.h"

#include <stdio.h>
#include <string.h>

static int g_checks, g_failures;

static void check(int ok, const char *what)
{
    g_checks++;
    if (!ok) {
        g_failures++;
        printf("FAIL: %s\n", what);
    }
}

#define DRIVE "https://drive.usercontent.google.com/download?id=1a_B-c&export=download&confirm=t"

static void test_resolve_rewrite_known_sites_give_file_link(void)
{
    /* arrange */
    static const char *const cases[][2] = {
        { "https://pixeldrain.com/u/2XdabBq3", "https://pixeldrain.com/api/file/2XdabBq3?download" },
        { "https://www.pixeldrain.com/u/2XdabBq3?embed", "https://pixeldrain.com/api/file/2XdabBq3?download" },
        { "https://drive.google.com/file/d/1a_B-c/view?usp=sharing", DRIVE },
        { "https://drive.google.com/file/u/0/d/1a_B-c/view", DRIVE },
        { "https://drive.google.com/open?id=1a_B-c", DRIVE },
        { "https://docs.google.com/uc?export=download&id=1a_B-c", DRIVE },
        { "https://drive.google.com/file/d/1a_B-c/view?usp=sharing&resourcekey=0-x_y", DRIVE "&resourcekey=0-x_y" },
        { "https://www.dropbox.com/s/abc/game.zip?dl=0", "https://www.dropbox.com/s/abc/game.zip?dl=1" },
        { "https://www.dropbox.com/scl/fi/abc/game.zip?rlkey=k1&st=z&dl=0", "https://www.dropbox.com/scl/fi/abc/game.zip?rlkey=k1&st=z&dl=1" },
        { "https://www.dropbox.com/s/abc/game.zip", "https://www.dropbox.com/s/abc/game.zip?dl=1" },
        { "https://dropbox.com/scl/fi/abc/game.zip?dl=0&rlkey=k1#top", "https://dropbox.com/scl/fi/abc/game.zip?rlkey=k1&dl=1" },
        { "https://github.com/o/r/blob/main/dir/file.bin?raw=true", "https://github.com/o/r/raw/main/dir/file.bin" },
    };
    char out[4096];
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        /* act */
        int ok = resolve_rewrite(cases[i][0], out, sizeof(out));
        /* assert */
        check(cases[i][1][0] ? ok && !strcmp(out, cases[i][1]) : !ok, cases[i][0]);
    }
}

static void test_resolve_rewrite_other_links_are_left_alone(void)
{
    /* arrange */
    static const char *const urls[] = {
        "https://pixeldrain.com/api/file/2XdabBq3", "https://pixeldrain.com.evil.example/u/2XdabBq3",
        "https://evil.example/https://pixeldrain.com/u/x", "https://pixeldrain.com/u/", "https://drive.google.com/drive/folders/1a",
        "https://drive.usercontent.google.com/download?id=1a", "https://www.dropbox.com/home",
        "https://github.com/o/r/releases/download/v1/blob/f.bin", "https://github.com/o/r", "https://github.com/",
        "ftp://pixeldrain.com/u/x", "https://www.mediafire.com/file/k/f.zip/file", "https://example.org/f.bin",
    };
    char out[4096];
    /* act + assert */
    for (size_t i = 0; i < sizeof(urls) / sizeof(urls[0]); i++) check(!resolve_rewrite(urls[i], out, sizeof(out)), urls[i]);
    check(!resolve_rewrite("https://pixeldrain.com/u/2XdabBq3", out, 20), "a link that does not fit is refused");
}

static void test_resolve_mediafire_page_button_gives_link(void)
{
    /* arrange */
    char out[4096];
    const char *page = "<html><a href=\"https://www.mediafire.com/x\">no</a><a class=\"input popsok\" aria-label=\"Download file\"\n"
                       " href=\"https://download123.mediafire.com/tok/k4/F%20ile.zip?a=1&amp;b=2\" id=\"downloadButton\" rel=\"nofollow\">";
    /* the code is https://download1.mediafire.com/t/k/f.7z */
    const char *scrambled = "<a class=\"popsok\" href=\"javascript:void(0)\" id=\"downloadButton\" "
                            "data-scrambled-url=\"aHR0cHM6Ly9kb3dubG9hZDEubWVkaWFmaXJlLmNvbS90L2svZi43eg==\">";
    /* act + assert */
    check(resolve_mediafire_page(page, out, sizeof(out)) && !strcmp(out, "https://download123.mediafire.com/tok/k4/F%20ile.zip?a=1&b=2"),
          "the button's link is found and unescaped");
    check(resolve_mediafire_page(scrambled, out, sizeof(out)) && !strcmp(out, "https://download1.mediafire.com/t/k/f.7z"),
          "a scrambled link is found");
    check(!resolve_mediafire_page("<a href=\"https://evil.example/f\" id=\"downloadButton\">", out, sizeof(out)), "another site's link is refused");
    check(!resolve_mediafire_page("<a href=\"https://mediafire.com.evil.example/f\" id=\"downloadButton\">", out, sizeof(out)),
          "a lookalike is refused");
    check(!resolve_mediafire_page("<html>File removed</html>", out, sizeof(out)), "a page without the button gives nothing");
    check(!resolve_mediafire_page("<a id=\"downloadButton\" href=\"https://downl", out, sizeof(out)), "a cut page gives nothing");
}

static void test_resolve_scan_page_finds_file_link(void)
{
    char out[300];
    const char *plain = "<a href=\"https://x.test/s.css\">c</a><a href=\"https://st.test/a/My%20Game%2B.pkg?sig=1\">Download</a>";
    const char *json = "{\"url\":\"https:\\/\\/st.test\\/f\\/game.part1.rar\"}";
    check(resolve_scan_page(plain, out, sizeof(out)) && !strcmp(out, "https://st.test/a/My%20Game%2B.pkg?sig=1"), "plain link");
    check(resolve_scan_page(json, out, sizeof(out)) && !strcmp(out, "https://st.test/f/game.part1.rar"), "json link");
    check(!resolve_scan_page("<a href=\"https://x.test/page\">x</a>", out, sizeof(out)), "no file link");
}

static void test_resolve_rootz_reads_token_and_answer(void)
{
    char tok[512], out[512], why[160];
    int wait = -1;
    const char *page = "5:[\\\"$\\\",null,{\\\"shortId\\\":\\\"264lHc\\\",\\\"pageToken\\\":\\\"MjY0bEhjOjU5ODk4OTY.L993Yo2d-_x\\\"}]";
    check(resolve_rootz_token(page, tok, sizeof(tok)) && !strcmp(tok, "MjY0bEhjOjU5ODk4OTY.L993Yo2d-_x"), "Rootz token in escaped JSON");
    check(resolve_rootz_token("{\"pageToken\":\"abcdefgh.ij\"}", tok, sizeof(tok)) && !strcmp(tok, "abcdefgh.ij"), "Rootz token in plain JSON");
    check(!resolve_rootz_token("<html>no token</html>", tok, sizeof(tok)), "no token in a page without one");
    check(!resolve_rootz_token("\"pageToken\":\"abc\"", tok, sizeof(tok)), "a too short token is refused");
    check(!resolve_rootz_token("\"pageToken\":\"abcdefgh\r\nX: y\"", tok, sizeof(tok)) || !strchr(tok, '\r'), "a token never carries a line break");
    check(resolve_rootz_answer("{\"success\":true,\"data\":{\"fileId\":\"f-123\",\"downloadAllowed\":true,\"waitSeconds\":5,\"cooldownRemaining\":0}}",
                               "rootz.so", out, sizeof(out), &wait, why, sizeof(why)) &&
          !strcmp(out, "https://rootz.so/api/files/proxy-download/f-123") && wait == 5, "Rootz answer gives proxy-download and the wait");
    check(!resolve_rootz_answer("{\"success\":true,\"data\":{\"fileId\":\"f\",\"passwordProtected\":true}}", "rootz.so", out, sizeof(out), &wait, why, sizeof(why)) &&
          strstr(why, "password"), "a file with a password is said so");
    check(!resolve_rootz_answer("{\"success\":false,\"error\":\"File not found\"}", "rootz.so", out, sizeof(out), &wait, why, sizeof(why)) &&
          !strcmp(why, "File not found"), "the site's error is kept");
    check(!resolve_rootz_answer("{\"success\":true,\"data\":{\"fileId\":\"../x?y\"}}", "rootz.so", out, sizeof(out), &wait, why, sizeof(why)), "a strange file id is refused");
}

static void test_resolve_akirabox_reads_id_and_answer(void)
{
    char id[64], out[512], why[200];
    check(resolve_akirabox_id("/obj3jKDDdzDx/file", id, sizeof(id)) && !strcmp(id, "obj3jKDDdzDx"), "AkiraBox id from /<id>/file");
    check(resolve_akirabox_id("/abcd1234/file?x=1", id, sizeof(id)) && !strcmp(id, "abcd1234"), "AkiraBox id with a query");
    check(!resolve_akirabox_id("/downloads", id, sizeof(id)), "/downloads holds no id");
    check(!resolve_akirabox_id("/abc/file", id, sizeof(id)), "a too short id is refused");
    check(!resolve_akirabox_id("/abcd1234/files", id, sizeof(id)), "only /file");
    check(resolve_akirabox_answer("{\"url\":\"https:\\/\\/download.akirabox.com\\/uploads\\/x.rar?access=1.2\",\"preview\":null}", out, sizeof(out), why, sizeof(why)) &&
          !strcmp(out, "https://download.akirabox.com/uploads/x.rar?access=1.2"), "AkiraBox answer gives the link");
    check(!resolve_akirabox_answer("{\"captcha\":true}", out, sizeof(out), why, sizeof(why)) && strstr(why, "captcha"), "a captcha is said so");
    check(!resolve_akirabox_answer("{\"error\":\"Please wait\"}", out, sizeof(out), why, sizeof(why)) && !strcmp(why, "Please wait"), "the site's error is kept");
    check(!resolve_akirabox_answer("{\"url\":\"javascript:alert(1)\"}", out, sizeof(out), why, sizeof(why)) && !out[0], "only an https link is taken");
}

static void test_resolve_1fichier_reads_counter_and_answer(void)
{
    char out[512], why[200];
    int wait = -1;
    char u[128];
    check(resolve_1fichier_url("/?60jwx1dtwtdf2v8qmsyc&af=2899507", u, sizeof(u)) && !strcmp(u, "https://1fichier.com/?60jwx1dtwtdf2v8qmsyc"), "1fichier link without the affiliate code");
    check(resolve_1fichier_url("/?uqhma3vpsc9t8m86rrtm", u, sizeof(u)) && !strcmp(u, "https://1fichier.com/?uqhma3vpsc9t8m86rrtm"), "a plain 1fichier link stays");
    check(!resolve_1fichier_url("/?short", u, sizeof(u)) && !resolve_1fichier_url("/console/", u, sizeof(u)), "not a file link");
    char nm[256];
    check(resolve_1fichier_name("<span class=\"tier-name\">teste-ps4dm.zip</span>", nm, sizeof(nm)) && !strcmp(nm, "teste-ps4dm.zip"), "1fichier file name");
    check(resolve_1fichier_name("<span class=\"tier-name\">A &amp; B [v1].rar </span>", nm, sizeof(nm)) && !strcmp(nm, "A & B [v1].rar"), "entities undone, end trimmed");
    check(!resolve_1fichier_name("<p>no name</p>", nm, sizeof(nm)), "no name in another page");
    check(resolve_1fichier_counter("<script> var ct = 60; function ctt()") == 60, "1fichier counter read");
    check(resolve_1fichier_counter("<p>no counter</p>") == 60, "60 s when the page does not say");
    check(resolve_1fichier_counter("var ct = 900;") == 120, "a counter is capped");
    check(resolve_1fichier_answer("<a href=\"https://a-5.1fichier.com/c1290390693\" style=\"x\">Click here</a>", out, sizeof(out), &wait, why, sizeof(why)) &&
          !strcmp(out, "https://a-5.1fichier.com/c1290390693"), "1fichier link from the answer");
    check(!resolve_1fichier_answer("<a href=\"https://a-x.1fichier.com/c1\">", out, sizeof(out), &wait, why, sizeof(why)), "a- needs digits");
    check(!resolve_1fichier_answer("<a href=\"https://a-5.evil.com/1fichier.com/c1\">", out, sizeof(out), &wait, why, sizeof(why)), "only 1fichier's own host");
    check(!resolve_1fichier_answer("Warning! You must wait 3 minutes or subscribe", out, sizeof(out), &wait, why, sizeof(why)) && wait == 3, "the wait between downloads is read");
    check(!resolve_1fichier_answer("<input type=\"password\" name=\"pass\">", out, sizeof(out), &wait, why, sizeof(why)) && strstr(why, "password"), "a password is said so");
}

static void test_resolve_mega_link_key_name_answer(void)
{
    char id[64], name[256], out[512], at[256], why[200];
    uint8_t key[32], ak[16], nonce[8];
    long long size = 0;
    check(resolve_mega_link("https://mega.nz/file/EXBhFTyC#AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8", id, sizeof(id), key) &&
          !strcmp(id, "EXBhFTyC") && key[0] == 0 && key[31] == 31, "MEGA link: id and key");
    check(resolve_mega_link("https://mega.co.nz/#!EXBhFTyC!AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8", id, sizeof(id), key) &&
          !strcmp(id, "EXBhFTyC"), "old MEGA link #!id!key");
    check(!resolve_mega_link("https://mega.nz/file/EXBhFTyC", id, sizeof(id), key), "a MEGA link without the key is refused");
    check(!resolve_mega_link("https://mega.nz/file/EXBhFTyC#short", id, sizeof(id), key), "a short key is refused");
    resolve_mega_link("https://mega.nz/file/EXBhFTyC#AAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8", id, sizeof(id), key);
    resolve_mega_key(key, ak, nonce);
    check(ak[0] == (0 ^ 16) && ak[15] == (15 ^ 31) && nonce[0] == 16 && nonce[7] == 23, "MEGA key halves xored, nonce from the second half");
    /* attributes made with openssl enc -aes-128-cbc, zero IV */
    check(resolve_mega_name("-RMtXY1AY4xFKsofoUjAeIWJfCen5unbG5a-Nc0X9htGajRSvf8WVdFkTJrlgWzc", ak, name, sizeof(name)) &&
          !strcmp(name, "Jogo Teste [v1.02].rar"), "MEGA name deciphered");
    uint8_t wrong[16] = { 1 };
    check(!resolve_mega_name("-RMtXY1AY4xFKsofoUjAeIWJfCen5unbG5a-Nc0X9htGajRSvf8WVdFkTJrlgWzc", wrong, name, sizeof(name)) || strcmp(name, "Jogo Teste [v1.02].rar"),
          "a wrong key gives no name");
    check(resolve_mega_answer("[{\"s\":123456,\"at\":\"abc\",\"g\":\"https://gfs270n123.userstorage.mega.co.nz/dl/xyz\"}]", out, sizeof(out), &size, at, sizeof(at), why, sizeof(why)) &&
          size == 123456 && !strcmp(at, "abc") && !strncmp(out, "https://gfs270n123", 18), "MEGA answer: link, size, attributes");
    check(!resolve_mega_answer("[-9]", out, sizeof(out), &size, at, sizeof(at), why, sizeof(why)) && strstr(why, "not there"), "MEGA -9 said so");
    check(!resolve_mega_answer("-17", out, sizeof(out), &size, at, sizeof(at), why, sizeof(why)) && strstr(why, "limit"), "MEGA quota said so");
}

static void test_aes_ctr_matches_openssl(void)
{
    /* openssl enc -aes-128-ctr, key = MEGA's folded test key, iv = nonce then a zero counter */
    static const char *pt = "PS4DM mega ctr test vector, 40 bytes!!!!";
    static const uint8_t ct[40] = { 0xcd, 0xd1, 0xec, 0x2c, 0xba, 0x00, 0x39, 0x31, 0x5b, 0xb4, 0x8a, 0xd1, 0xf3, 0x60, 0x1d, 0xd4, 0x4e, 0xc4, 0x36, 0x50,
                                    0x46, 0x8a, 0xdd, 0x2e, 0xfa, 0x0b, 0xe5, 0x75, 0x9a, 0x9a, 0x53, 0xe7, 0xba, 0xe4, 0x09, 0x45, 0xb6, 0xe4, 0x3b, 0xf7 };
    uint8_t key[16], nonce[8], buf[40];
    for (int i = 0; i < 16; i++) key[i] = (uint8_t)(i ^ (i + 16));
    for (int i = 0; i < 8; i++) nonce[i] = (uint8_t)(16 + i);
    aes_t a;
    aes_ctr_init(&a, key);
    memcpy(buf, ct, 40);
    aes_ctr_xor(&a, nonce, 0, buf, 40);
    check(!memcmp(buf, pt, 40), "AES-CTR deciphers OpenSSL's vector");
    memcpy(buf, ct, 40);
    aes_ctr_xor(&a, nonce, 0, buf, 5);
    aes_ctr_xor(&a, nonce, 5, buf + 5, 20);
    aes_ctr_xor(&a, nonce, 25, buf + 25, 15);
    check(!memcmp(buf, pt, 40), "AES-CTR in pieces, from the middle of a block");
}

static void test_resolve_drive_form(void)
{
    char out[1024];
    static const char page[] = "<html><body><p>Google Drive can't scan this file for viruses.</p>"
        "<form id=\"download-form\" action=\"https://drive.usercontent.google.com/download\" method=\"get\">"
        "<input type=\"submit\" id=\"uc-download-link\" class=\"goog-inline-block\" value=\"Download anyway\"/>"
        "<input type=\"hidden\" name=\"id\" value=\"1xx8yUvx\"><input type=\"hidden\" name=\"export\" value=\"download\">"
        "<input type=\"hidden\" name=\"confirm\" value=\"t\"><input type=\"hidden\" name=\"uuid\" value=\"dcd8dfcb-dc4e\">"
        "<input type=\"hidden\" name=\"at\" value=\"AHZV:179\"></form></body></html>";
    check(resolve_drive_form(page, out, sizeof(out)) &&
          !strcmp(out, "https://drive.usercontent.google.com/download?id=1xx8yUvx&export=download&confirm=t&uuid=dcd8dfcb-dc4e&at=AHZV%3A179"),
          "Drive warning form rebuilt");
    check(!resolve_drive_form("<html>Quota exceeded</html>", out, sizeof(out)), "a page without the form is not one");
}

static void test_resolve_filekeeper_page(void)
{
    resolve_fk_t fk;
    static const char page[] = "<h1><span id=\"dl-filename\">x.pkg</span></h1>"
        "<div id=\"download-countdown\" class=\"w-full\"\n data-countdown=\"5\"\n data-code=\"92kwyzdit9uw\"\n data-referer=\"\"\n"
        " data-rand=\"\"\n data-method=\"\"\n data-has-password=\"false\"\n data-has-captcha=\"false\">"
        "<p>Initialising secure session</p></div>";
    check(resolve_filekeeper_page(page, &fk) && !strcmp(fk.code, "92kwyzdit9uw") && fk.countdown == 5 && !fk.password && !fk.captcha &&
          !strcmp(fk.method, "Free download") && !fk.rand[0], "FileKeeper countdown read");
    static const char pw[] = "<div id=\"download-countdown\" data-countdown=\"600\" data-code=\"abc\" data-rand=\"r1\" data-method=\"Free Download\""
        " data-has-password=\"true\" data-has-captcha=\"true\"></div>";
    check(resolve_filekeeper_page(pw, &fk) && fk.countdown == 30 && fk.password && fk.captcha && !strcmp(fk.rand, "r1") &&
          !strcmp(fk.method, "Free Download"), "FileKeeper: password, captcha, wait capped");
    check(!resolve_filekeeper_page("<html>404</html>", &fk), "not a FileKeeper download page");
}

static void test_resolve_xfs(void)
{
    char act[256], body[2048], link[512];
    resolve_xfs_t xi = { 0 };
    /* page 1: the standard XFileSharing template */
    static const char p1[] = "<Form method=\"POST\" action=''>\n"
        "<input type=\"hidden\" name=\"op\" value=\"download1\">\n<input type=\"hidden\" name=\"usr_login\" value=\"\">\n"
        "<input type=\"hidden\" name=\"id\" value=\"abc123def456\">\n<input type=\"hidden\" name=\"fname\" value=\"Game Part1.rar\">\n"
        "<input type=\"hidden\" name=\"referer\" value=\"\">\n"
        "<input type=\"submit\" name=\"method_free\" value=\"Free Download\">\n"
        "<input type=\"submit\" name=\"method_premium\" value=\"Premium Download\">\n</Form>";
    check(resolve_xfs_form(p1, NULL, act, sizeof(act), body, sizeof(body), &xi) == 1 && !act[0] &&
          !strcmp(body, "op=download1&usr_login=&id=abc123def456&fname=Game+Part1.rar&referer=&method_free=Free+Download") &&
          !strcmp(xi.fname, "Game Part1.rar") && !xi.captcha && !xi.password && xi.wait == 0, "XFS download1 form, free button only");
    /* page 2: countdown, rand, password */
    static const char p2[] = "<span id=\"countdown\"><span class=\"seconds\">15</span></span>"
        "<form name=\"F1\" method=\"POST\" action=\"https://host.example/abc123def456\">"
        "<input type=\"hidden\" name=\"op\" value=\"download2\"><input type=\"hidden\" name=\"id\" value=\"abc123def456\">"
        "<input type=\"hidden\" name=\"rand\" value=\"x7y8\"><input type=\"hidden\" name=\"referer\" value=\"\">"
        "<input type=\"hidden\" name=\"method_free\" value=\"Free Download\"><input type=\"hidden\" name=\"method_premium\" value=\"\">"
        "<input type=\"checkbox\" name=\"adblock_detected\" value=\"1\">"
        "Password: <input type=\"password\" name=\"password\" class=\"myForm\">"
        "<button id=\"downloadbtn\" class=\"btn\">Create Download Link</button></form>";
    check(resolve_xfs_form(p2, NULL, act, sizeof(act), body, sizeof(body), &xi) == 2 && xi.password && xi.wait == 15 &&
          !strcmp(act, "https://host.example/abc123def456") && !strstr(body, "adblock") && !strstr(body, "password="),
          "XFS download2: wait, password asked, unticked box left out");
    check(resolve_xfs_form(p2, "s3 cr", act, sizeof(act), body, sizeof(body), &xi) == 2 && strstr(body, "&password=s3+cr") != NULL,
          "XFS download2 with the password");
    static const char cap[] = "<form method=post><input type=hidden name=op value=download2><div class=\"g-recaptcha\" data-sitekey=x></div></form>";
    check(resolve_xfs_form(cap, NULL, act, sizeof(act), body, sizeof(body), &xi) == 2 && xi.captcha, "XFS with reCAPTCHA is seen");
    static const char code[] = "<form method=post><input type=hidden name=op value=download2><input type=\"text\" name=\"code\" class=\"captcha_code\"></form>";
    check(resolve_xfs_form(code, NULL, act, sizeof(act), body, sizeof(body), &xi) == 2 && xi.captcha, "XFS with its own code captcha is seen");
    check(!resolve_xfs_form("<form><input name=op value=login></form>", NULL, act, sizeof(act), body, sizeof(body), &xi), "not a download form");
    /* page 3: the link */
    static const char p3[] = "<a href=\"https://s12.host.example/d/tok/Game%20Part1.rar\">Game Part1.rar</a>";
    check(resolve_xfs_link(p3, "Game Part1.rar", link, sizeof(link)) && !strcmp(link, "https://s12.host.example/d/tok/Game%20Part1.rar"), "XFS link by the file name");
    static const char f1[] = "<Form name=\"F1\" method=\"POST\" action=\"\"><input type=\"hidden\" name=\"id\" value=\"q1\">"
        "<input type=\"hidden\" name=\"rand\" value=\"r2\"><input type=\"hidden\" name=\"referer\" value=\"\"></Form>";
    memset(&xi, 0, sizeof(xi));
    xi.page = "https://host.example/q1";
    check(resolve_xfs_form(f1, NULL, act, sizeof(act), body, sizeof(body), &xi) == 2 && strstr(body, "rand=r2") &&
          strstr(body, "referer=https%3A%2F%2Fhost.example%2Fq1"), "XFS form F1 without op, empty referer filled");
    check(resolve_xfs_link("<script>player.setup({file: \"https://v3.host.example/hls/x.mp4\"})</script>", "", link, sizeof(link)) &&
          !strcmp(link, "https://v3.host.example/hls/x.mp4"), "XFS player file:");
    check(resolve_xfs_link("<h2>Download Link</h2>\n<textarea cols=60>https://www12.host.example/d/abcd/Game.rar</textarea>", "", link, sizeof(link)) &&
          !strcmp(link, "https://www12.host.example/d/abcd/Game.rar"), "XFS Download Link textarea");
    check(resolve_xfs_link("<a href=\"https://s4.host.example:182/d/tok123/thing\">go</a>", "", link, sizeof(link)) &&
          !strcmp(link, "https://s4.host.example:182/d/tok123/thing"), "XFS /d/ server link");
    int w;
    check(resolve_xfs_problem("You have to wait 1 hour, 5 minutes, 20 seconds till next download", &w) == XFS_WAIT && w == 3920, "XFS wait limit parsed");
    check(resolve_xfs_problem("File Not Found", &w) == XFS_GONE, "XFS file gone");
    check(resolve_xfs_problem("This file is available for Premium Users only", &w) == XFS_PREMIUM, "XFS premium only");
    check(resolve_xfs_problem("Skipped countdown", &w) == XFS_AGAIN, "XFS skipped countdown: try again");
    check(resolve_xfs_problem("", &w) == XFS_NONE, "XFS no error");
    check(resolve_xfs_wait("<span id=\"countdown_str\">Wait <span id=\"cxc\">60</span> seconds</span>") == 60, "XFS countdown_str");
    static const char p4[] = "<span id=\"direct_link\"><a href=\"https://fs3.host.example/dl/xyz\">Click here</a></span>";
    check(resolve_xfs_link(p4, "", link, sizeof(link)) && !strcmp(link, "https://fs3.host.example/dl/xyz"), "XFS direct_link");
}

int main(void)
{
    test_resolve_xfs();
    test_resolve_filekeeper_page();
    test_resolve_drive_form();
    test_aes_ctr_matches_openssl();
    test_resolve_mega_link_key_name_answer();
    test_resolve_1fichier_reads_counter_and_answer();
    test_resolve_akirabox_reads_id_and_answer();
    test_resolve_rootz_reads_token_and_answer();
    test_resolve_scan_page_finds_file_link();
    test_resolve_rewrite_known_sites_give_file_link();
    test_resolve_rewrite_other_links_are_left_alone();
    test_resolve_mediafire_page_button_gives_link();
    printf("test_resolve: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures != 0;
}
