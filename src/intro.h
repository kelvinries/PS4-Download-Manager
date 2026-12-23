#ifndef PS4DM_INTRO_H
#define PS4DM_INTRO_H
/* The intro animation of the app (PS4DM_INTRO, assets/intro_<language>.bin made by tools/make_intro.py): its frames
 * one by one, and its sound. Plain C, so it is tested on the PC too. */
#include <stddef.h>
#include <stdint.h>

typedef struct intro intro_t;

/* NULL when bin is not an intro */
intro_t *intro_open(const uint8_t *bin, size_t len);
void intro_info(const intro_t *in, int *w, int *h, int *frames, int *fps);
/* The next frame (w*h pixels, 0xAARRGGBB), or NULL after the last one or on a broken file */
const uint32_t *intro_next(intro_t *in);
/* Which tiles that frame changed: tiles_x * tiles_y flags (row by row), each tile*tile pixels (smaller at the edges) */
const uint8_t *intro_changed(const intro_t *in, int *tiles_x, int *tiles_y, int *tile);
/* The whole sound, 48000 Hz stereo 16-bit (malloc'd, *bytes its size); NULL when none */
int16_t *intro_audio(intro_t *in, size_t *bytes);
void intro_close(intro_t *in);

#endif
