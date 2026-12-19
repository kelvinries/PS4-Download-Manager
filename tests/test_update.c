/* The update notice (src/update.c): versions, GitHub's release answer, the .sha256 file, a file's SHA-256 */
#include "update.h"

#include <stdio.h>
#include <string.h>

static int g_checks, g_fail;
static void check(int ok, const char *what)
{
    g_checks++;
    if (!ok) {
        g_fail++;
        printf("FAIL: %s\n", what);
    }
}

static void test_versions(void)
{
    check(upd_version_cmp("0.16.10", "0.16.9") > 0, "version: 0.16.10 is newer than 0.16.9 (numbers, not text)");
    check(upd_version_cmp("v0.16.43", "0.16.43") == 0, "version: a leading v is skipped");
    check(upd_version_cmp("0.17.0", "0.16.99") > 0, "version: the minor number counts first");
    check(upd_version_cmp("1.0", "0.99.99") > 0, "version: two numbers are enough");
    check(upd_version_cmp("0.16.42", "0.16.43") < 0, "version: older is smaller");
    check(upd_version_cmp("junk", "0.0.0") == 0, "version: unreadable is 0.0.0");
}

static const char *k_release =
    "{\"url\":\"x\",\"tag_name\":\"v0.16.43\",\"name\":\"PS4DM 0.16.43\",\"draft\":false,\"prerelease\":false,"
    "\"body\":\"- Aviso de atualiza\\u00e7\\u00e3o\\r\\n- Corre\\u00e7\\u00f5es\",\"author\":{\"login\":\"someone\",\"id\":1},"
    "\"assets\":[{\"name\":\"PS4DM-0.16.43.pkg.sha256\",\"size\":90,\"digest\":\"sha256:1111111111111111111111111111111111111111111111111111111111111111\","
    "\"browser_download_url\":\"https://github.com/o/r/releases/download/v0.16.43/PS4DM-0.16.43.pkg.sha256\"},"
    "{\"name\":\"PS4DM-0.16.43.pkg\",\"size\":14562573,\"uploader\":{\"login\":\"someone\"},"
    "\"digest\":\"sha256:ABCDEF0123456789abcdef0123456789ABCDEF0123456789abcdef0123456789\","
    "\"browser_download_url\":\"https://github.com/o/r/releases/download/v0.16.43/PS4DM-0.16.43.pkg\"}]}";

static void test_release(void)
{
    static upd_release_t r;
    check(upd_parse_release(k_release, &r), "release: read");
    check(!strcmp(r.version, "0.16.43") && !strcmp(r.tag, "v0.16.43"), "release: version from the tag");
    check(!strcmp(r.pkg_name, "PS4DM-0.16.43.pkg") && r.pkg_size == 14562573, "release: the .pkg asset, not the .sha256 one");
    check(strstr(r.pkg_url, "/releases/download/v0.16.43/PS4DM-0.16.43.pkg") != NULL, "release: its link");
    check(!strcmp(r.sha, "abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789"), "release: GitHub's digest, lower-cased");
    check(strstr(r.sha_url, ".sha256") != NULL, "release: the .sha256 asset is kept too");
    check(strstr(r.notes, "Aviso de atualização") != NULL, "release: the notes, unescaped");

    char draft[4096];
    snprintf(draft, sizeof(draft), "%s", k_release);
    char *d = strstr(draft, "\"draft\":false");
    memcpy(d, "\"draft\":true,", 13);
    check(!upd_parse_release(draft, &r), "release: a draft is not offered");
    check(!upd_parse_release("{\"tag_name\":\"v1.0.0\",\"assets\":[]}", &r), "release: no .pkg, nothing to offer");
    {
        /* 0.16.54: the testers' channel */
        const char *list = "[{\"tag_name\":\"v0.16.60\",\"prerelease\":false,\"assets\":[{\"name\":\"PS4DM.pkg\",\"browser_download_url\":\"https://x/a.pkg\"}]},"
                           "{\"tag_name\":\"teste-v0.0.40\",\"prerelease\":true,\"draft\":true,\"assets\":[{\"name\":\"PS4DM-TESTE-0.0.40.pkg\",\"browser_download_url\":\"https://x/d.pkg\"}]},"
                           "{\"tag_name\":\"teste-v0.0.35\",\"prerelease\":true,\"body\":\"notas\",\"assets\":[{\"name\":\"PS4DM-TESTE-0.0.35.pkg\",\"size\":10,\"browser_download_url\":\"https://x/t.pkg\"}]},"
                           "{\"tag_name\":\"teste-v0.0.33\",\"prerelease\":true,\"assets\":[{\"name\":\"PS4DM-TESTE-0.0.33.pkg\",\"browser_download_url\":\"https://x/o.pkg\"}]}]";
        check(upd_parse_test_release(list, &r) && !strcmp(r.version, "0.0.35") && !strcmp(r.pkg_url, "https://x/t.pkg") && !strcmp(r.notes, "notas"),
              "test channel: the newest teste- pre-release that is not a draft");
        check(!upd_parse_test_release("[{\"tag_name\":\"v0.16.60\",\"prerelease\":false,\"assets\":[{\"name\":\"a.pkg\",\"browser_download_url\":\"https://x/a.pkg\"}]}]", &r),
              "test channel: an official release is never offered to the test app");
        check(!upd_parse_release("{\"tag_name\":\"teste-v0.0.35\",\"prerelease\":true,\"assets\":[{\"name\":\"a.pkg\",\"browser_download_url\":\"https://x/a.pkg\"}]}", &r),
              "test channel: the real app never takes a pre-release");
    }
    check(!upd_parse_release("{\"message\":\"Not Found\"}", &r), "release: GitHub's 404 answer");
    check(!upd_parse_release("<html>", &r), "release: not JSON");
}

static void test_sha_file(void)
{
    char out[65];
    check(upd_parse_sha_file("9F86D081884C7D659A2FEAA0C55AD015A3BF4F1B2B0B822CD15D6C15B0F00A08  PS4DM-0.16.43.pkg\n", out) &&
              !strcmp(out, "9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08"),
          "sha file: sha256sum's format");
    check(!upd_parse_sha_file("abc123 too short", out), "sha file: no 64-digit word");
    check(!upd_parse_sha_file("9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08ff", out), "sha file: 66 digits is not a SHA-256");
}

static void test_file_sha(void)
{
    const char *p = "/tmp/ps4dm-test-update.bin";
    FILE *f = fopen(p, "wb");
    fputs("test", f);
    fclose(f);
    char hex[65];
    check(upd_file_sha256(p, hex) && !strcmp(hex, "9f86d081884c7d659a2feaa0c55ad015a3bf4f1b2b0b822cd15d6c15b0f00a08"), "file sha: of \"test\"");
    remove(p);
    check(!upd_file_sha256(p, hex), "file sha: a missing file");
}

int main(void)
{
    test_versions();
    test_release();
    test_sha_file();
    test_file_sha();
    printf("test_update: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail != 0;
}
