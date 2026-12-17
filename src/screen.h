#ifndef PS4DM_SCREEN_H
#define PS4DM_SCREEN_H

/* The console's own screen (see ui.c). Starts a thread that redraws it twice a second. On the PS4 it needs the
 * video library; without it, or after a start that did not finish, nothing is drawn. On a PC, set
 * PS4DM_SCREEN_DUMP to a file name to get the picture as a PPM, for looking at the layout. */
void screen_start(const char *state_dir, int port);
void screen_stop(void);
/* Main loop, every tick: logs when the TV picture is stuck in one step (0.16.34). */
void screen_watch(void);

#endif
