#ifndef VIEW_H
#define VIEW_H
/* The background service's own page (PSDM_VIEW_PORT): downloads, extraction and installs, to look at only, while the app
 * is closed or frozen behind a game. The app's page (web.c, PSDM_PORT) cannot answer then, and a frozen app still
 * holds its port, so this one has another. Nothing here changes anything. */
int view_start(const char *state_dir);
void view_stop(void);
#endif /* VIEW_H */
