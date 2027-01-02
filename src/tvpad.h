#ifndef PS4DM_TVPAD_H
#define PS4DM_TVPAD_H

#include <stddef.h>

/* The controller on the TV's update card (0.16.50). Its own thread, not the screen's (that one must stay light:
 * PS4 menus felt slow with the app open, 0.16.6-0.16.12). It reads the controller only while the card is up:
 *   a newer version: X downloads it, O hides the card for that version;
 *   downloaded: X installs (the app closes and comes back updated), O hides.
 * The page keeps working as before; the card just does the same from the sofa. */
void tvpad_start(void);
void tvpad_stop(void);

/* For the screen: dismissed = the version hidden with O ("" none); usable = the controller could be opened
 * (otherwise the card says to use the page). */
void tvpad_view(char *dismissed, size_t n, int *usable);

/* The release text on the card (0.16.52): the d-pad scrolls it; the screen says how far it can go */
int tvpad_scroll(void);
void tvpad_scroll_max(int max);

/* Support on the TV (ui_apoio.h): 0 no controller or not in Portuguese, 1 Triangle can open its window, 2 it is open */
int tvpad_apoio(void);

#endif
