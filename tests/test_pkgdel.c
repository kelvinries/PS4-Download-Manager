/* "Delete the PKG after installing" (src/pkgdel.c): deleted only when the installed copy matches */
#include "pkgdel.h"
#include "fs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int bad, n;
#define CHECK(c, what) do { n++; if (!(c)) { bad++; printf("FAIL %s (%s)\n", what, why); } } while (0)
static char root[64], why[1400];
static int used;
static int busy(const char *p) { (void)p; return used; }
static void mk(const char *p, const char *cid, size_t size, long flip) /* flip >= 0: that byte changed; -2: the second half still empty (a copy not over) */
{
    char f[600], cmd[700];
    snprintf(f, sizeof(f), "%s%s", root, p);
    snprintf(cmd, sizeof(cmd), "mkdir -p \"$(dirname '%s')\"", f);
    if (system(cmd)) exit(2);
    unsigned char *b = malloc(size);
    for (size_t i = 0; i < size; i++) b[i] = (unsigned char)(i * 31 + i / 977);
    memcpy(b, "\x7f" "CNT", 4);
    memcpy(b + 0x40, cid, 36);
    if (flip >= 0) b[flip] ^= 1;
    if (flip == -2) memset(b + size / 2, 0, size - size / 2 - 70000);
    FILE *o = fopen(f, "wb");
    fwrite(b, 1, size, o);
    fclose(o);
    free(b);
}
static char *at(const char *p) { static char f[600]; snprintf(f, sizeof(f), "%s%s", root, p); return f; }
static int there(const char *p) { return access(at(p), F_OK) == 0; }

int main(void)
{
    snprintf(root, sizeof(root), "/tmp/pkgdelXXXXXX");
    if (!mkdtemp(root)) return 2;
    const char *G = "UP0006-CUSA14204_00-UFC4000000000000", *D = "UP0006-CUSA14204_00-CUR0010000000000";
    const size_t Z = 5000000;
    fs_set_busy_check(busy);
#define DEL(p) pkgdel_after_install(root, at(p), 1, why, sizeof(why))
    mk("/usb/g.pkg", G, Z, -1);
    CHECK(!DEL("/usb/g.pkg") && there("/usb/g.pkg"), "not installed: kept");
    mk("/user/app/CUSA14204/app.pkg", G, Z - 1, -1);
    CHECK(!DEL("/usb/g.pkg") && there("/usb/g.pkg"), "another size: kept");
    mk("/user/app/CUSA14204/app.pkg", G, Z, 0x60);
    CHECK(!DEL("/usb/g.pkg") && there("/usb/g.pkg"), "different at the start: kept");
    mk("/user/app/CUSA14204/app.pkg", G, Z, (long)Z - 1);
    CHECK(!DEL("/usb/g.pkg") && there("/usb/g.pkg"), "different at the end: kept");
    mk("/user/app/CUSA14204/app.pkg", G, Z, -2);
    CHECK(!DEL("/usb/g.pkg") && there("/usb/g.pkg"), "right size and end, a part not copied yet: kept");
    mk("/user/app/CUSA14204/app.pkg", G, Z, -1);
    used = 1;
    CHECK(!DEL("/usb/g.pkg") && there("/usb/g.pkg"), "in use: kept");
    used = 0;
    CHECK(DEL("/usb/g.pkg") && !there("/usb/g.pkg"), "the game matches: deleted");
    CHECK(there("/user/app/CUSA14204/app.pkg"), "the installed game stays");
    CHECK(!DEL("/usb/g.pkg"), "gone already: no harm");
    /* an update beside the installed game: another file, its own folder */
    mk("/usb/u.pkg", G, Z + 4096, -1);
    CHECK(!DEL("/usb/u.pkg") && there("/usb/u.pkg"), "only the game is there: the update is kept");
    mk("/user/patch/CUSA14204/patch.pkg", G, Z + 4096, -1);
    CHECK(DEL("/usb/u.pkg") && !there("/usb/u.pkg"), "the update matches: deleted");
    mk("/usb/d.pkg", D, 70000, -1);
    mk("/user/addcont/CUSA14204/CUR0010000000001/ac.pkg", D, 70000, -1);
    CHECK(!DEL("/usb/d.pkg") && there("/usb/d.pkg"), "another DLC's folder: kept");
    mk("/user/addcont/CUSA14204/CUR0010000000000/ac.pkg", D, 70000, -1);
    CHECK(DEL("/usb/d.pkg") && !there("/usb/d.pkg"), "the DLC matches: deleted");
    mk("/usb/s.pkg", "UP0006-CUSA00001_00-SMALL00000000000", 300, -1);
    mk("/mnt/ext0/user/app/CUSA00001/app.pkg", "UP0006-CUSA00001_00-SMALL00000000000", 300, -1);
    CHECK(DEL("/usb/s.pkg") && !there("/usb/s.pkg"), "on the extended storage, a tiny one: deleted");
    /* never the installed copy itself */
    CHECK(!DEL("/user/app/CUSA14204/app.pkg") && there("/user/app/CUSA14204/app.pkg"), "the installed game itself: kept");
    char l[600];
    snprintf(l, sizeof(l), "%s/usb/link.pkg", root);
    CHECK(link(at("/user/app/CUSA14204/app.pkg"), l) == 0 && !DEL("/usb/link.pkg") && there("/usb/link.pkg"), "the same file by another name: kept");
    mk("/usb/x.pkg", "UP0006-../../../x_00-UFC4000000000000", Z, -1);
    CHECK(!DEL("/usb/x.pkg") && there("/usb/x.pkg"), "a strange content id: kept");
    char cmd[100];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
    if (system(cmd)) return 2;
    printf("%d checks, %d failures\n", n, bad);
    return bad != 0;
}
