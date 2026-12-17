/* Signatures and certificate chains made by OpenSSL (tests/gen_x509.py) must give the answer written next to them. */
#include "crypt.h"
#include "x509.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int g_checks, g_failures;

static void check(int ok, const char *what, int line)
{
    g_checks++;
    if (!ok) {
        g_failures++;
        printf("FAIL line %d: %s\n", line, what);
    }
}

static size_t unhex(const char *s, uint8_t *out, size_t max)
{
    if (!strcmp(s, "-")) return 0;
    size_t n = 0;
    while (s[0] && s[1] && s[0] != ',' && s[0] != ' ' && s[0] != '\n' && n < max) {
        unsigned v;
        sscanf(s, "%2x", &v);
        out[n++] = (uint8_t)v;
        s += 2;
    }
    return n;
}

static char *readall(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)l + 1);
    *n = fread(b, 1, (size_t)l, f);
    b[*n] = 0;
    fclose(f);
    return b;
}

/* P-256 ECDH, a vector made with OpenSSL (ecparam -genkey, pkeyutl -derive) */
static const uint8_t VA_PRIV[32]={0x73,0x8b,0x64,0x10,0xa7,0x91,0x1b,0xad,0xcd,0x98,0xc6,0x63,0xee,0xbf,0xcc,0x21,0xe2,0x96,0xfd,0xb9,0x1a,0x9f,0xb2,0x19,0x55,0xd7,0x97,0xf4,0xdc,0x60,0x78,0xc0};
static const uint8_t VA_PUB[65]={0x04,0xb3,0x6d,0x39,0x4d,0x84,0x13,0x90,0x92,0x08,0x31,0x38,0x53,0x5f,0x1f,0x7a,0x09,0x6f,0x8b,0xae,0xc0,0xf4,0x3d,0xef,0xd1,0xeb,0x69,0xaf,0x3b,0x6f,0xda,0xba,0xd7,0x3b,0xce,0x27,0x23,0x0f,0x14,0x90,0xc6,0xd8,0x32,0x78,0x70,0x5f,0xcc,0x2e,0x37,0x9a,0xc4,0x58,0x6e,0xa2,0xf1,0xb0,0xb7,0x94,0x4a,0x8c,0x7f,0x10,0xa7,0xba,0xeb};
static const uint8_t VB_PUB[65]={0x04,0xdb,0xca,0x16,0xa8,0x9a,0xbc,0x15,0x5c,0x53,0xaf,0xba,0x4b,0x23,0x67,0xfc,0xb2,0x52,0xdd,0xc1,0x18,0x8f,0x5e,0xc4,0xf5,0x81,0x64,0xbb,0x24,0xdf,0x05,0x3c,0x19,0x51,0xcf,0xb1,0xfa,0xca,0x66,0xf8,0x89,0x64,0xea,0x2b,0x04,0xb6,0x9d,0x43,0x8d,0x8e,0x74,0xd5,0xe7,0xdc,0x86,0x41,0x66,0x34,0x39,0xa1,0x2a,0x23,0xdd,0x38,0x8b};
static const uint8_t VSHARED[32]={0x6a,0x67,0x42,0x05,0xeb,0x21,0x3f,0x53,0x64,0x1f,0x30,0xfd,0x36,0x23,0x82,0x23,0xd6,0x36,0x60,0xec,0x45,0xd6,0x2d,0xc4,0x02,0x0f,0x92,0x0a,0x0c,0x55,0x5a,0xdf};

static void test_p256_ecdh_matches_openssl(void)
{
    uint8_t pub[65], sh[32], bad[65];
    check(x509_p256_ecdh(VA_PRIV, VB_PUB, pub, sh) && !memcmp(pub, VA_PUB, 65) && !memcmp(sh, VSHARED, 32), "P-256 ECDH gives OpenSSL's public key and shared secret", __LINE__);
    memcpy(bad, VB_PUB, 65);
    bad[64] ^= 1;
    check(!x509_p256_ecdh(VA_PRIV, bad, pub, sh), "a point off the curve is refused", __LINE__);
    uint8_t zero[32] = { 0 };
    check(!x509_p256_ecdh(zero, VB_PUB, pub, sh), "a zero scalar is refused", __LINE__);
}

int main(int argc, char **argv)
{
    test_p256_ecdh_matches_openssl();
    if (argc < 2) { puts("usage: test_x509 DIR"); return 1; }
    char path[512];
    size_t pn;
    snprintf(path, sizeof(path), "%s/roots.pem", argv[1]);
    char *pem = readall(path, &pn);
    if (!pem) { puts("no roots.pem"); return 1; }
    x509_set_roots(pem, pn);
    snprintf(path, sizeof(path), "%s/cases.txt", argv[1]);
    FILE *f = fopen(path, "r");
    if (!f) { puts("no cases.txt"); return 1; }
    char *line = NULL;
    size_t cap = 0;
    int ln = 0, nsig = 0, nchain = 0, nhash = 0;
    static uint8_t a[20000], b[20000], c[20000];
    while (getline(&line, &cap, f) > 0) {
        ln++;
        char *tok[8];
        int nt = 0;
        for (char *t = strtok(line, " \n"); t && nt < 8; t = strtok(NULL, " \n")) tok[nt++] = t;
        if (nt == 5 && !strcmp(tok[0], "HASH")) {
            uint8_t m[2000], d[64];
            size_t mn = unhex(tok[1], m, sizeof(m));
            sha256_t s2;
            sha256_init(&s2); sha256_update(&s2, m, mn); sha256_final(&s2, d);
            char hex[200];
            for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", d[i]);
            check(!strcmp(hex, tok[2]), "sha256", ln);
            sha512_t s5;
            sha384_init(&s5); sha512_update(&s5, m, mn); sha512_final(&s5, d);
            for (int i = 0; i < 48; i++) sprintf(hex + i * 2, "%02x", d[i]);
            check(!strcmp(hex, tok[3]), "sha384", ln);
            sha512_init(&s5); sha512_update(&s5, m, mn); sha512_final(&s5, d);
            for (int i = 0; i < 64; i++) sprintf(hex + i * 2, "%02x", d[i]);
            check(!strcmp(hex, tok[4]), "sha512", ln);
            nhash++;
        } else if (nt == 6 && !strcmp(tok[0], "SIG")) {
            size_t kn = unhex(tok[2], a, sizeof(a)), mn = unhex(tok[3], b, sizeof(b)), sn = unhex(tok[4], c, sizeof(c));
            int got = x509_verify_signature(a, kn, atoi(tok[1]), b, mn, c, sn);
            check(got == atoi(tok[5]), atoi(tok[5]) ? "a good signature was refused" : "a bad signature was accepted", ln);
            nsig++;
        } else if (nt == 5 && !strcmp(tok[0], "CHAIN")) {
            const uint8_t *certs[10];
            size_t lens[10];
            int n = 0;
            static uint8_t pool[60000];
            size_t used = 0;
            for (char *p = tok[4]; *p && n < 10;) {
                size_t l = unhex(p, pool + used, sizeof(pool) - used);
                certs[n] = pool + used;
                lens[n++] = l;
                used += l;
                p += l * 2;
                if (*p == ',') p++;
            }
            char why[160] = "";
            uint8_t spki[700];
            size_t sl = 0;
            int got = x509_verify_chain(certs, lens, n, tok[1], atoll(tok[2]), spki, sizeof(spki), &sl, why, sizeof(why));
            char what[260];
            snprintf(what, sizeof(what), "chain for %s: wanted %s (%s)", tok[1], tok[3][0] == '1' ? "ok" : "refused", why);
            check(got == atoi(tok[3]) && (!got || sl > 0), what, ln);
            nchain++;
        }
    }
    free(line);
    fclose(f);
    printf("test_x509: %d hashes, %d signatures, %d chains, %d checks, %d failures\n", nhash, nsig, nchain, g_checks, g_failures);
    return g_failures != 0;
}
