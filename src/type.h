#ifndef PS4DM_TYPE_H
#define PS4DM_TYPE_H
/* The TV's letters, drawn from their outlines: any size, smooth, each letter with its own width. */
#include <stdint.h>

enum { OUTFIT_200, OUTFIT_300, OUTFIT_400, OUTFIT_500, OUTFIT_600, FIGTREE_500, FIGTREE_600, FIGTREE_700, INTER_400, INTER_600, INTER_700, SAIRA_400, SAIRA_500, SAIRA_600, SAIRA_700, SAIRA_800, CHAKRA_500, CHAKRA_600, CHAKRA_700,
       /* from here on in the package's letras.bin, read when first asked for */
       URBANIST_200, URBANIST_500, URBANIST_600, CORMORANT_500, CORMORANT_600, JOST_400, TYPE_FACES }; /* the order of tools/gen_outline.py */

/* how wide the text is, in points of the screen; space is added after each letter */
float type_width(const char *s, int face, int size, float space);
/* draws it from x, with the letters standing on y; returns where it ends. The picture is w x h */
float type_draw(uint32_t *px, int pitch, int w, int h, float x, int y, const char *s, int face, int size, float space, uint32_t col);
/* the text, or, when it is wider than max, the text without its middle (the end of a file's name has the part's number) */
const char *type_fit(const char *s, int face, int size, float space, float max, char *buf, int buf_size);
#endif
