/* PS4 Download Manager: modules of the PS5 original that this version does not have.
 *
 * The PS5 app could register a tile on the home screen (launcher), which is not ported yet. (Catch,
 * opening the console's browser to catch a file link, now lives in src/catch.c. Zip extraction is:
 * src/extract.c. Installing PKGs is: src/pkg.c.) The page and the server still call launcher, so it
 * answers "not available" and does nothing.
 */
#include "launcher.h"

#include <stdio.h>
#include <string.h>

/* ---- launcher: the home screen tile */
int launcher_install(int port)
{
    (void)port;
    return 0;
}
