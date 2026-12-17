/* A small QR code encoder: byte mode, level L, versions 1 to 4 (one data block each), the best of the 8 masks. */
#include "qr.h"

#include <string.h>

static const int k_data[5] = { 0, 19, 34, 55, 80 };  /* data codewords, level L */
static const int k_ec[5] = { 0, 7, 10, 15, 20 };     /* error correction codewords */

static uint8_t g_exp[512], g_log[256];

static void gf_init(void)
{
    int x = 1;
    for (int i = 0; i < 255; i++) {
        g_exp[i] = (uint8_t)x;
        g_log[x] = (uint8_t)i;
        x <<= 1;
        if (x & 0x100) x ^= 0x11d;
    }
    for (int i = 255; i < 512; i++) g_exp[i] = g_exp[i - 255];
}

static uint8_t gf_mul(uint8_t a, uint8_t b) { return a && b ? g_exp[g_log[a] + g_log[b]] : 0; }

/* Reed-Solomon remainder of data (n bytes) for ec check bytes */
static void rs(const uint8_t *data, int n, int ec, uint8_t *out)
{
    uint8_t gen[32] = { 1 };
    int gl = 1;
    for (int i = 0; i < ec; i++) { /* gen *= (x - a^i) */
        uint8_t next[32] = { 0 };
        for (int j = 0; j < gl; j++) {
            next[j] ^= gf_mul(gen[j], g_exp[i]);
            next[j + 1] ^= gen[j];
        }
        gl++;
        memcpy(gen, next, sizeof(gen));
    }
    /* gen is lowest degree first; the division wants highest first */
    uint8_t rem[32] = { 0 };
    for (int i = 0; i < n; i++) {
        uint8_t f = data[i] ^ rem[0];
        memmove(rem, rem + 1, (size_t)ec - 1);
        rem[ec - 1] = 0;
        for (int j = 0; j < ec; j++) rem[j] ^= gf_mul(gen[ec - 1 - j], f);
    }
    memcpy(out, rem, (size_t)ec);
}

typedef struct {
    int n;
    uint8_t m[QR_MAX * QR_MAX], fn[QR_MAX * QR_MAX]; /* module, is a function pattern */
} qr_t;

static void setf(qr_t *q, int x, int y, int dark)
{
    if (x < 0 || y < 0 || x >= q->n || y >= q->n) return;
    q->m[y * q->n + x] = (uint8_t)dark;
    q->fn[y * q->n + x] = 1;
}

static void finder(qr_t *q, int cx, int cy)
{
    for (int dy = -4; dy <= 4; dy++)
        for (int dx = -4; dx <= 4; dx++) {
            int d = dx < 0 ? -dx : dx, e = dy < 0 ? -dy : dy, m = d > e ? d : e;
            setf(q, cx + dx, cy + dy, m != 4 && m != 2);
        }
}

static void format_bits(qr_t *q, int mask)
{
    int data = (1 << 3) | mask; /* level L = 01 */
    int rem = data;
    for (int i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    int bits = ((data << 10) | rem) ^ 0x5412;
    for (int i = 0; i <= 5; i++) setf(q, 8, i, (bits >> i) & 1);
    setf(q, 8, 7, (bits >> 6) & 1);
    setf(q, 8, 8, (bits >> 7) & 1);
    setf(q, 7, 8, (bits >> 8) & 1);
    for (int i = 9; i < 15; i++) setf(q, 14 - i, 8, (bits >> i) & 1);
    for (int i = 0; i < 8; i++) setf(q, q->n - 1 - i, 8, (bits >> i) & 1);
    for (int i = 8; i < 15; i++) setf(q, 8, q->n - 15 + i, (bits >> i) & 1);
    setf(q, 8, q->n - 8, 1);
}

static int mask_bit(int mask, int x, int y)
{
    switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return (x * y) % 2 + (x * y) % 3 == 0;
    case 6: return ((x * y) % 2 + (x * y) % 3) % 2 == 0;
    default: return ((x + y) % 2 + (x * y) % 3) % 2 == 0;
    }
}

static int penalty(const qr_t *q)
{
    int n = q->n, p = 0;
#define M(x, y) q->m[(y) * n + (x)]
    for (int pass = 0; pass < 2; pass++) {
        for (int a = 0; a < n; a++) {
            int run = 1;
            for (int b = 1; b < n; b++) {
                int cur = pass ? M(a, b) : M(b, a), prev = pass ? M(a, b - 1) : M(b - 1, a);
                if (cur == prev) {
                    run++;
                    if (run == 5) p += 3;
                    else if (run > 5) p++;
                } else run = 1;
            }
            /* 1:1:3:1:1 finder-like patterns */
            for (int b = 0; b + 10 < n + 0 && b + 6 < n; b++) {
                int v[7];
                for (int k = 0; k < 7; k++) v[k] = pass ? M(a, b + k) : M(b + k, a);
                if (v[0] && !v[1] && v[2] && v[3] && v[4] && !v[5] && v[6]) p += 40;
            }
        }
    }
    for (int y = 0; y + 1 < n; y++)
        for (int x = 0; x + 1 < n; x++)
            if (M(x, y) == M(x + 1, y) && M(x, y) == M(x, y + 1) && M(x, y) == M(x + 1, y + 1)) p += 3;
    int dark = 0;
    for (int i = 0; i < n * n; i++) dark += q->m[i];
    int k = dark * 100 / (n * n) - 50;
    if (k < 0) k = -k;
    p += (k / 5) * 10;
#undef M
    return p;
}

int qr_make(const char *text, uint8_t out[QR_MAX * QR_MAX])
{
    size_t len = strlen(text);
    int ver = 0;
    for (int v = 1; v <= 4; v++)
        if ((int)len <= k_data[v] - 2 && (4 + 8 + len * 8 + 4 <= (size_t)k_data[v] * 8 || (4 + 8 + len * 8 <= (size_t)k_data[v] * 8))) {
            ver = v;
            break;
        }
    if (!ver) return 0;
    gf_init();
    int nd = k_data[ver], ne = k_ec[ver];
    uint8_t cw[100] = { 0 };
    /* bit stream: mode 0100, count (8 bits), the bytes, terminator, padding */
    int nb = 0;
    uint8_t bitbuf[100] = { 0 };
#define PUT(val, cnt) \
    for (int i_ = (cnt) - 1; i_ >= 0; i_--) { \
        if (((val) >> i_) & 1) bitbuf[nb >> 3] |= (uint8_t)(0x80 >> (nb & 7)); \
        nb++; \
    }
    PUT(4, 4);
    PUT((int)len, 8);
    for (size_t i = 0; i < len; i++) PUT((uint8_t)text[i], 8);
    int cap = nd * 8;
    for (int i = 0; i < 4 && nb < cap; i++) nb++; /* terminator (zeros) */
    nb = (nb + 7) & ~7;
    memcpy(cw, bitbuf, (size_t)(nb / 8));
    for (int i = nb / 8, pad = 0; i < nd; i++, pad ^= 1) cw[i] = pad ? 0x11 : 0xEC;
    rs(cw, nd, ne, cw + nd);
    int total = nd + ne;

    qr_t q;
    memset(&q, 0, sizeof(q));
    q.n = 17 + 4 * ver;
    int n = q.n;
    finder(&q, 3, 3);
    finder(&q, n - 4, 3);
    finder(&q, 3, n - 4);
    for (int i = 8; i < n - 8; i++) { /* timing */
        setf(&q, i, 6, i % 2 == 0);
        setf(&q, 6, i, i % 2 == 0);
    }
    if (ver >= 2) { /* one alignment pattern */
        int c = n - 7;
        for (int dy = -2; dy <= 2; dy++)
            for (int dx = -2; dx <= 2; dx++) {
                int d = dx < 0 ? -dx : dx, e = dy < 0 ? -dy : dy, m = d > e ? d : e;
                setf(&q, c + dx, c + dy, m != 1);
            }
    }
    format_bits(&q, 0); /* reserves the format areas */
    uint8_t base[QR_MAX * QR_MAX], fnmap[QR_MAX * QR_MAX];
    /* place the codewords in the zigzag */
    int bit = 0, up = 1;
    for (int x = n - 1; x > 0; x -= 2) {
        if (x == 6) x--;
        for (int k = 0; k < n; k++) {
            int y = up ? n - 1 - k : k;
            for (int c = 0; c < 2; c++) {
                int xx = x - c;
                if (q.fn[y * n + xx]) continue;
                int v = bit < total * 8 ? (cw[bit >> 3] >> (7 - (bit & 7))) & 1 : 0;
                q.m[y * n + xx] = (uint8_t)v;
                bit++;
            }
        }
        up = !up;
    }
    memcpy(base, q.m, sizeof(base));
    memcpy(fnmap, q.fn, sizeof(fnmap));
    int best = -1, bestp = 1 << 30;
    for (int mask = 0; mask < 8; mask++) {
        memcpy(q.m, base, sizeof(base));
        for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++)
                if (!fnmap[y * n + x] && mask_bit(mask, x, y)) q.m[y * n + x] ^= 1;
        format_bits(&q, mask);
        int p = penalty(&q);
        if (p < bestp) {
            bestp = p;
            best = mask;
        }
    }
    memcpy(q.m, base, sizeof(base));
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (!fnmap[y * n + x] && mask_bit(best, x, y)) q.m[y * n + x] ^= 1;
    format_bits(&q, best);
    memcpy(out, q.m, (size_t)(n * n));
    return n;
}
