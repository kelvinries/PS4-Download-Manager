#ifndef WEB_H
#define WEB_H

/* The page and its HTTP API on `port`, served from its own thread. The routes are in SPECS.md,
 * "Contracts". */

/* Starts the server. log_path is the file /api/log reads. Returns 1 on success. */
int web_init(int port, const char *log_path);

/* 1 once the page asked the payload to stop (POST /api/exit). */
int web_exit_requested(void);

/* 0.16.54: a line for the top of the page's Log tab (version, the CPU check): it stays there and goes with
 * "Copy log" even after the log itself has moved past it (the tab shows only the last 32 KB). */
void web_info_add(const char *line);

/* Stops the server. */
void web_cleanup(void);

#endif /* WEB_H */
