#include "theme.h"
#include "log.h"

#include <stdio.h>
#include <string.h>

static const char *const k_name[THEME_COUNT] = { "classic", "anime", "gold", "blue", "aurora", "ruby", "panel", "waves" };
static char g_path[320];
static int g_theme;

static int find(const char *name)
{
    for (int i = 0; i < THEME_COUNT; i++)
        if (!strcmp(name, k_name[i])) return i;
    return -1;
}

void theme_init(const char *state_dir)
{
    char b[16] = "";
    snprintf(g_path, sizeof(g_path), "%s/theme.txt", state_dir);
    FILE *f = fopen(g_path, "rb");
    if (f) {
        size_t n = fread(b, 1, sizeof(b) - 1, f);
        b[n] = 0;
        b[strcspn(b, "\r\n ")] = 0;
        fclose(f);
    }
    int t = find(!strcmp(b, "glass") ? "anime" : b); /* it took the glass one's place (0.0.160) */
    __atomic_store_n(&g_theme, t < 0 ? THEME_CLASSIC : t, __ATOMIC_RELAXED);
}

int theme_get(void)
{
    return __atomic_load_n(&g_theme, __ATOMIC_RELAXED);
}

const char *theme_name(int theme)
{
    return k_name[theme >= 0 && theme < THEME_COUNT ? theme : 0];
}

int theme_set(const char *name)
{
    char tmp[340];
    int t = find(name);
    if (t < 0 || !g_path[0]) return 0;
    snprintf(tmp, sizeof(tmp), "%s.tmp", g_path);
    FILE *f = fopen(tmp, "wb");
    int ok = f && fputs(name, f) >= 0;
    if (f && fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, g_path) != 0) {
        log_line("theme: not saved");
        return 0;
    }
    __atomic_store_n(&g_theme, t, __ATOMIC_RELAXED);
    log_line("theme: %s", name);
    return 1;
}
