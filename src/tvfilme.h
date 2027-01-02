#ifndef PS4DM_TVFILME_H
#define PS4DM_TVFILME_H
#include "tvanim.h"

/* The Anime theme's moving TV: the recorded scene (src/filme.c) with the words over it (src/ui_anime.h). Each 5% has a loop of 3 seconds, kept
 * unpacked in memory; the next one is made ready behind it and the two melt into each other. */

/* plays while the theme is this one and no card is over it; as tvanim_run. Returns at once, *played 0, when it cannot */
int tvfilme_run(const tvanim_t *t, const ui_state_t *st, int cur, int *played);
void tvfilme_end(void); /* gives the memory back: another theme is on */

/* room for FILME_ROOM pictures, kept until tvfilme_end; NULL: not enough memory. The intro uses it too */
#define FILME_ROOM 180
uint8_t *tvfilme_room(void);
/* one still picture of the scene behind the words, for when it does not move (a card over it, no memory) */
void tvfilme_still(const ui_state_t *st);
/* the theme's intro, lang 0 pt, 1 en, 2 tr; first(arg): its first picture is on the TV. *shown: pictures shown, 0 when it cannot play */
int tvfilme_intro(const tvanim_t *t, int lang, int cur, void (*first)(void *), void *arg, int *shown);

/* the words: what they are made of, and how much of the scene is seen through them */
typedef struct { uint32_t *pre; uint8_t *seen; short l[UI_H], r[UI_H]; } words_t;
int words_make(words_t *w, const ui_state_t *s, uint32_t *a, uint32_t *b); /* a, b: two pictures to work on */
/* picture a (melting into b) with the words, if any, onto the TV's memory; by two threads */
void tvfilme_show(const uint8_t *a, const uint8_t *b, int melt, const words_t *w, uint32_t *dst);

extern const uint32_t *ui_anime_pic;
extern uint32_t ui_anime_col;
#endif
