#ifndef THEME_H
#define THEME_H
/* The look of the page, the TV and the intro, chosen on the page ("Temas"). Kept in <state_dir>/theme.txt, not in
 * settings.json: the daemon also writes that file and would drop a key it does not know. */
enum { THEME_CLASSIC, THEME_ANIME, THEME_GOLD, THEME_BLUE, THEME_AURORA, THEME_RUBY, THEME_PANEL, THEME_WAVES, THEME_COUNT };
void theme_init(const char *state_dir);
int theme_get(void);
const char *theme_name(int theme); /* "classic", "anime", "gold", "blue", "aurora", "ruby", "panel", "waves" */
int theme_set(const char *name);   /* saves it; 0 when there is no such theme or it was not saved */
#endif
