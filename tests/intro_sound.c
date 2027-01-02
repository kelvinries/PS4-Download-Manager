/* The sound of an intro's file, read as the TV reads it (src/screen.c). Ends with 1 when it does not come: it hung the TV in the 0.0.160. */
#include "intro.h"
#include <stdlib.h>
#include <unistd.h>
int main(int c, char **v)
{
    int bad = 0;
    alarm(20);
    for (int i = 1; i < c; i++) {
        FILE *f = fopen(v[i], "rb");
        intro_t *in = f ? intro_open_file(f, 0) : NULL;
        size_t n = 0;
        int16_t *p = in ? intro_audio(in, &n) : NULL;
        printf("%s: %zu bytes of sound\n", v[i], n);
        fflush(stdout);
        if (!p || n < 100000) bad = 1;
        free(p);
        intro_close(in);
    }
    size_t n = 0;
    int16_t *p = intro_pcm_file("assets/temas/som_anime.pcm", &n), top = 0;
    for (size_t i = 0; p && i < n / 2; i++) if (p[i] > top) top = p[i];
    printf("som_anime.pcm: %zu bytes, loudest %d\n", n, top);
    if (n != 6 * 48000 * 4 || top < 20000) bad = 1;
    free(p);
    if (intro_pcm_file("not/there", &n) || n) bad = 1;
    printf(bad ? "intro_sound: FAILED\n" : "intro_sound: ok\n");
    return bad;
}
