#ifndef PS4DM_SCREEN_H
#define PS4DM_SCREEN_H

/* The console's own screen (see ui.c). Starts a thread that redraws it twice a second. On the PS4 it needs the
 * video library; without it, or after a start that did not finish, nothing is drawn. On a PC, set
 * PS4DM_SCREEN_DUMP to a file name to get the picture as a PPM, for looking at the layout. */
void screen_start(const char *state_dir, int port);
#ifdef PS4DM_INTRO
void screen_intro_start(const char *state_dir); /* the intro plays while the app starts */
#endif
void screen_stop(void);
/* Main loop, every tick: logs when the TV picture is stuck in one step (0.16.34). */
void screen_watch(void);

/* Takes the system's launch picture away (once; later calls do nothing). */
void screen_hide_splash(const char *why);
/* the PS4's menu or a game is in front of the app */
int screen_hidden(void);

#endif
