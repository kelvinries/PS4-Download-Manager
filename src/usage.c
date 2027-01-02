/* See usage.h */
#include "usage.h"

#include "http.h"
#include "json.h"
#include "log.h"
#include "util.h"
#include "version.h"

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef PSDM_TITLE_ID
#define PSDM_TITLE_ID "BREW00084"
#endif
#define COUNT_URL "https://ps4dm-count.ps4dm.workers.dev/p"
#define FIRST_MS  (30 * 1000)
#define EVERY_MS  (6LL * 3600 * 1000) /* an app left open for days counts on each of them */
#define RETRY_MS  (30LL * 60 * 1000)

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_path[320], g_last[12], g_fw[12];
static int g_on = 1, g_stop;

static const char *count_url(void)
{
#if defined(PS4DM_APP)
    return COUNT_URL;
#else
    const char *u = getenv("PS4DM_COUNT_URL"); /* a PC build is not a console: only a test sets this */
    return u ? u : "";
#endif
}

/* "2026-12-31", nothing else: it goes back into a JSON */
static int is_day(const char *s)
{
    if (strlen(s) != 10) return 0;
    for (int i = 0; i < 10; i++)
        if (i == 4 || i == 7 ? s[i] != '-' : s[i] < '0' || s[i] > '9') return 0;
    return 1;
}

static int save_locked(void)
{
    char tmp[340];
    if (!g_path[0]) return 0;
    snprintf(tmp, sizeof(tmp), "%s.tmp", g_path);
    FILE *f = fopen(tmp, "wb");
    int ok = f && fprintf(f, "{\"on\":%s,\"last\":\"%s\"}\n", g_on ? "true" : "false", g_last) > 0;
    if (f && fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, g_path) != 0) {
        log_line("usage: not saved");
        return 0;
    }
    return 1;
}

static void load(void)
{
    char b[128] = "", day[16] = "";
    FILE *f = fopen(g_path, "rb");
    g_on = 1;
    g_last[0] = 0;
    if (!f) return;
    b[fread(b, 1, sizeof(b) - 1, f)] = 0;
    fclose(f);
    g_on = json_bool(b, "on", 1);
    json_str(b, "last", day, sizeof(day));
    if (is_day(day)) snprintf(g_last, sizeof(g_last), "%s", day);
}

void usage_firmware(const char *fw)
{
    snprintf(g_fw, sizeof(g_fw), "%s", fw);
}

int usage_available(void)
{
    return count_url()[0] != 0;
}

int usage_on(void)
{
    pthread_mutex_lock(&g_lock);
    int on = g_on;
    pthread_mutex_unlock(&g_lock);
    return on;
}

int usage_set(int on)
{
    pthread_mutex_lock(&g_lock);
    int was = g_on;
    g_on = on != 0;
    int ok = save_locked();
    if (!ok) g_on = was;
    pthread_mutex_unlock(&g_lock);
    if (ok) log_line("usage: anonymous count %s", on ? "on" : "off");
    return ok;
}

int usage_body(char *out, size_t n)
{
    pthread_mutex_lock(&g_lock);
    int len = snprintf(out, n, "{\"v\":\"%s\",\"t\":%d,\"fw\":\"%s\",\"last\":\"%s\"}", PSDM_VERSION,
                       strcmp(PSDM_TITLE_ID, "BREW00084") != 0, g_fw, g_last);
    pthread_mutex_unlock(&g_lock);
    return len;
}

int usage_send(void)
{
    char body[128], out[256] = "", err[192] = "", day[16] = "";
    int status = 0;
    if (!usage_on() || !usage_available()) return 0;
    int len = usage_body(body, sizeof(body));
    if (!http_call("POST", count_url(), 0, NULL, "application/json", body, (size_t)len, out, sizeof(out), &status, err, sizeof(err))) {
        log_line("usage: not counted: %s", err);
        return 0;
    }
    json_str(out, "day", day, sizeof(day));
    if (status != 200 || !is_day(day)) {
        log_line("usage: not counted (HTTP %d)", status);
        return 0;
    }
    pthread_mutex_lock(&g_lock);
    int fresh = strcmp(g_last, day) != 0, ok = 1;
    if (fresh) {
        snprintf(g_last, sizeof(g_last), "%s", day);
        ok = save_locked();
    }
    pthread_mutex_unlock(&g_lock);
    if (fresh) log_line("usage: counted for %s, sent only %s", day, body);
    return ok;
}

static void *thread_main(void *arg)
{
    (void)arg;
    log_thread_name("usage");
    long long next = now_ms() + FIRST_MS;
#ifndef PS4DM_APP
    if (getenv("PS4DM_COUNT_NOW")) next = 0;
#endif
    while (!__atomic_load_n(&g_stop, __ATOMIC_RELAXED)) {
        if (now_ms() >= next && usage_on()) next = now_ms() + (usage_send() ? EVERY_MS : RETRY_MS);
        sleep_ms(1000);
    }
    return NULL;
}

void usage_init(const char *state_dir)
{
    pthread_t th;
    pthread_mutex_lock(&g_lock);
    snprintf(g_path, sizeof(g_path), "%s/usage.json", state_dir);
    load();
    pthread_mutex_unlock(&g_lock);
    if (!usage_available()) return;
    log_line("usage: anonymous count %s", usage_on() ? "on" : "off");
    if (pthread_create(&th, NULL, thread_main, NULL) == 0) pthread_detach(th); /* never waited for: a slow answer must not hold the closing */
}

void usage_stop(void)
{
    __atomic_store_n(&g_stop, 1, __ATOMIC_RELAXED);
}
