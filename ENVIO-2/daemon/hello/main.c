/* PS4 Download Manager daemon -- step 1: prove a standalone payload can load through GoldHEN's
 * PayLoader Server (port 9090) and keep running on its own, independent of whatever game is open,
 * before porting any download code into it. See daemon/README.md for the full plan and the setup
 * steps.
 *
 * Port 9090 does not echo the payload's stdout back to the sender like elfldr's interactive mode
 * does, so instead of printing to a terminal, this writes a line to a log file on /data every few
 * seconds. /data is a writable partition you can already reach over the FTP server GoldHEN exposes
 * (port 2121). The test: send this payload, wait ~15s, download /data/ps4dm_daemon_test.log over
 * FTP and confirm it has several lines with growing timestamps. Then open a real game, wait a
 * minute, and download the file again -- if the timestamps kept advancing with the game open, the
 * payload survived the game launch, which is the whole point of this step. */

#include <stdio.h>
#include <time.h>
#include <unistd.h>

#define LOG_PATH "/data/ps4dm_daemon_test.log"

int main(void)
{
    for (;;) {
        time_t now = time(NULL);
        char buf[64];
        struct tm tmv;
        localtime_r(&now, &tmv);
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmv);

        FILE *f = fopen(LOG_PATH, "a");
        if (f != NULL) {
            fprintf(f, "still here: %s\n", buf);
            fclose(f);
        }

        sleep(5);
    }

    return 0;
}
