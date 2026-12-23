#ifndef UI_TEXT_H
#define UI_TEXT_H

/* The PS5 notifications, in the console's language: Portuguese or English. */

typedef enum {
    UI_RUNNING,      /* %s version */
    UI_RUNNING_IP,   /* %s version, %s IP, %d port */
    UI_DL_STARTED,   /* %s file name */
    UI_DL_DONE,      /* %s file name */
    UI_DL_FAILED,    /* %s file name */
    UI_EXTRACT_DONE, /* %s file name */
    UI_EXTRACT_FAILED,  /* %s file name */
    UI_PKG_DONE,     /* %s game or file name */
    UI_PKG_FAILED,   /* %s game or file name */
    UI_NEED_PW,
    UI_WAIT_GAME,    /* %s file name -- 0.16.59: an update/DLC waits for its game's paused or failed download */      /* %s file name -- 0.16.59: an automatic extraction needs its password */
    UI_STOPPED,
    UI_CRASH,        /* %d signal */
    UI_COUNT
} ui_msg_t;

/* The text of msg in the console's language. */
const char *ui_text(ui_msg_t msg);

/* "pt", "en" or "tr": the language in use (the page's choice, else the console's). */
const char *ui_lang_code(void);

/* 0.16.54: <state_dir>/ui_lang.txt keeps the choice; the app also records the console's language there. */
void ui_lang_init(const char *state_dir);
/* "pt", "en", "tr" or "auto" (follow the console). Returns 0 for anything else. */
int ui_lang_set(const char *choice);
/* The choice saved: "pt", "en", "tr" or "auto". */
const char *ui_lang_choice(void);

#endif /* UI_TEXT_H */
