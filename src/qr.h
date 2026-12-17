#ifndef PS4DM_QR_H
#define PS4DM_QR_H

#include <stdint.h>

#define QR_MAX 33 /* version 4 */

/* A QR code for text (byte mode, error correction L, versions 1 to 4: up to 78 bytes). The modules go into
 * out (size * size bytes, 1 = dark). Returns the side in modules, or 0 when the text is too long. */
int qr_make(const char *text, uint8_t out[QR_MAX * QR_MAX]);

#endif
