#ifndef PS4DM_INTRO_H
#define PS4DM_INTRO_H
/* The intro animation of the app (PS4DM_INTRO, assets/intro_<language>.bin made by tools/make_intro.py): its frames
 * one by one, and its sound. Plain C, so it is tested on the PC too. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct intro intro_t;

/* NULL when bin is not an intro */
/* lang: 0 pt, 1 en, 2 tr -- for the themes' files, which hold the three languages */
intro_t *intro_open(const uint8_t *bin, size_t len, int lang);
void intro_info(const intro_t *in, int *w, int *h, int *frames, int *fps);
/* The next frame (w*h pixels, 0xAARRGGBB), or NULL after the last one or on a broken file */
const uint32_t *intro_next(intro_t *in);
/* Which tiles that frame changed: tiles_x * tiles_y flags (row by row), each tile*tile pixels (smaller at the edges) */
const uint8_t *intro_changed(const intro_t *in, int *tiles_x, int *tiles_y, int *tile);
/* The whole sound, 48000 Hz stereo 16-bit (malloc'd, *bytes its size); NULL when none */
int16_t *intro_audio(intro_t *in, size_t *bytes);
/* a sound kept as it is (48000 Hz stereo 16-bit, no header), as intro_audio gives it; NULL: not there */
int16_t *intro_pcm_file(const char *path, size_t *bytes);
void intro_close(intro_t *in);

/* The same from a file still being read (0.0.148): the animation begins with its first part, a thread reads the rest. The intro
 * keeps the file and its memory, and ends both in intro_close. NULL: not an animation, or no memory; f is closed then too. */
intro_t *intro_open_file(FILE *f, int lang);

/* The frames made ahead by threads of their own (0.0.147): a heavy moment (the arrow of the Classic intro landing) took longer
 * than a frame lasts, and 8 pictures in a row were skipped. A file in parts (PSDMINT4, 0.0.151) has one thread per part, each with
 * its own frames. To be opened after the first intro_next. bytes: how much they keep, more when the file's frames need it. NULL: no
 * memory or thread, or the first intro's file; then intro_next is used as before. After ahead_open only ahead_* may be used on
 * the intro, until ahead_close. */
typedef struct ahead ahead_t;
ahead_t *ahead_open(intro_t *in, size_t bytes);
/* waits for the next frame and marks its tiles in each of the two lists; the picture (w x h), or NULL at the end */
const uint32_t *ahead_next(ahead_t *a, uint8_t *mark0, uint8_t *mark1);
void ahead_close(ahead_t *a);

#endif
