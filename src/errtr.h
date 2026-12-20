#ifndef PS4DM_ERRTR_H
#define PS4DM_ERRTR_H

#include <stddef.h>

#include "json.h"

/* Error messages in the chosen language (0.16.52): in -> out, turned into Portuguese when pt, else into English */
void err_tr(const char *in, char *out, size_t n, int lang);

/* The whole table for the page, as [[en, pt], ...] longest English first */
void err_tr_json(jb_t *b);

#endif
