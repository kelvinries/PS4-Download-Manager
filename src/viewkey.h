#ifndef VIEWKEY_H
#define VIEWKEY_H
/* view.json, how the app tells the background service who may follow the downloads with the app closed (view.c):
 *   key   32 hex digits, made once and kept: the page saves it, so nobody types a code while the TV shows a game
 *   code  the TV's code of the app's last start, for a phone that never opened the page */
#include <stddef.h>
#define VIEWKEY_LEN 32

/* The app: writes the code, making the key when there is none. key (VIEWKEY_LEN + 1) gets it, "" when it could not. */
void viewkey_publish(const char *state_dir, const char *code, char *key);
/* Reads both; "" for what is missing or damaged. */
void viewkey_read(const char *state_dir, char *key, char *code, size_t coden);

#endif /* VIEWKEY_H */
