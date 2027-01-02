#ifndef USAGE_H
#define USAGE_H
/* The active users count (0.0.138): how many consoles open the app per day, week and month. The app tells our own
 * server (tools/count-worker) three things: its version, the firmware, and the last DAY it was counted. No ID of any
 * kind is made or sent, so the server only keeps sums. Can be turned off on the page. Kept in <state_dir>/usage.json,
 * not in settings.json: the daemon also writes that file and would drop a key it does not know. */
#include <stddef.h>
void usage_firmware(const char *fw);       /* "13.04"; not called: unknown */
void usage_init(const char *state_dir);    /* starts the thread; the first count is 30 s after the app opens */
void usage_stop(void);
int usage_on(void);
int usage_set(int on);                     /* 0 when it could not be saved */
int usage_available(void);                 /* 0: this build counts nothing (a PC build) */
/* for the tests */
int usage_body(char *out, size_t n);
int usage_send(void);                      /* 1 when it was counted (or already had been today) */
#endif
