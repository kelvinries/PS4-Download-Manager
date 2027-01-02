#include "viewkey.h"
#include "json.h"
#include "log.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

extern int getentropy(void *buf, size_t buflen);

/* 1 with r full of random bytes: the kernel's, or /dev/urandom where the console's library has no working getentropy() */
static int random_key(unsigned char *r, size_t n)
{
    static const unsigned char zero[VIEWKEY_LEN / 2];
    memset(r, 0, n);
    if (getentropy(r, n) == 0 && memcmp(r, zero, n) != 0) return 1;
    FILE *f = fopen("/dev/urandom", "rb");
    size_t got = f ? fread(r, 1, n, f) : 0;
    if (f) fclose(f);
    return got == n && memcmp(r, zero, n) != 0;
}

void viewkey_read(const char *state_dir, char *key, char *code, size_t coden)
{
    char path[320], b[256];
    key[0] = code[0] = 0;
    snprintf(path, sizeof(path), "%s/view.json", state_dir);
    FILE *f = fopen(path, "rb");
    if (!f) return;
    size_t n = fread(b, 1, sizeof(b) - 1, f);
    fclose(f);
    b[n] = 0;
    char k[VIEWKEY_LEN + 8] = "";
    if (json_str(b, "key", k, sizeof(k)) && strlen(k) == VIEWKEY_LEN && strspn(k, "0123456789abcdef") == VIEWKEY_LEN)
        memcpy(key, k, VIEWKEY_LEN + 1);
    if (!json_str(b, "code", code, coden)) code[0] = 0;
}

void viewkey_publish(const char *state_dir, const char *code, char *key)
{
    char old[16], path[320], tmp[340];
    viewkey_read(state_dir, key, old, sizeof(old));
    if (key[0] && !strcmp(old, code)) return;
    if (!key[0]) {
        unsigned char r[VIEWKEY_LEN / 2];
        /* no random source: no key (it must not be guessable); the code still works */
        if (random_key(r, sizeof(r)))
            for (size_t i = 0; i < sizeof(r); i++) snprintf(key + 2 * i, 3, "%02x", r[i]);
        else log_line("viewkey: no random source: following with the app closed uses the TV's code only");
    }
    snprintf(path, sizeof(path), "%s/view.json", state_dir);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    int ok = f && fprintf(f, "{\"key\":\"%s\",\"code\":\"%s\"}\n", key, code) > 0;
    if (f && fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, path) != 0) {
        log_line("viewkey: not saved: following the downloads with the app closed asks for an older code");
        key[0] = 0;
    }
}
