#ifndef PS4DM_PROBE_H
#define PS4DM_PROBE_H

/* A tiny diagnostic page on port 8131, started before anything else: it says which start-up step the app
 * is in, what the file system allows, and the end of the log. It lives or dies with the app, so if the
 * page cannot be reached the process is gone; if it is reached, the text says how far the start got. */
void probe_start(void);
void probe_set_log(const char *path);

#endif
