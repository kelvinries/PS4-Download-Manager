#ifndef PS4DM_FILME_H
#define PS4DM_FILME_H
/* The Anime theme's recorded pictures (assets/temas/filme_anime*.bin, made by assets/intro-src/anime-filme): clips of 1920x1080
 * pictures in pieces that are unpacked apart from each other, so several threads can work at once. Plain C, tested on the PC too.
 * A picture is kept as Y (full size), then Cb and Cr (half size), full range. Each 8x8 block: a DCT of the difference from the picture
 * before (in a piece's first picture: of the block itself), rounded; what did not change costs nothing. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define FILME_W 1920
#define FILME_H 1080
#define FILME_LINES 1088 /* kept: whole blocks */
#define FILME_BYTES ((size_t)FILME_W * FILME_LINES * 3 / 2)
#define FILME_CLIPS 32

typedef struct {
    FILE *f;
    int fps, piece, clips; /* piece: the pictures of each piece but a clip's last */
    int frames[FILME_CLIPS], first[FILME_CLIPS];
    uint32_t *at; /* each piece: where, how long */
    int pieces;
} filme_t;

filme_t *filme_open(const char *path); /* NULL: not there, or not such a file */
void filme_close(filme_t *m);
/* unpacks one piece; dst(arg, k): where its picture k goes (FILME_BYTES); made(arg, k): it is there. Several threads may do this at
 * once. Stops when *stop is set. 0 when the file is broken or stopped */
int filme_piece(filme_t *m, int clip, int piece, uint8_t *(*dst)(void *, int), void (*made)(void *, int), void *arg, const volatile int *stop);
int filme_pieces(const filme_t *m, int clip);

/* lines y0..y1 (even) of picture a, or of a melting into b (w 0..256), into 0xAARRGGBB */
void filme_rgb(const uint8_t *a, const uint8_t *b, int w, int y0, int y1, uint32_t *dst);

/* shared with the packer */
void filme_idct(const int16_t *c, int16_t *out); /* 64 coefficients -> 64 differences */
int filme_step(int k, int colour);
extern const uint8_t filme_zig[64];
#endif
