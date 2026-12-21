#include "screen.h"

#include "dl.h"
#include "errtr.h"
#include "fs.h"
#include "log.h"
#include "settings.h"
#include "torbox.h"
#include "ui.h"
#include "tvpad.h"
#include "update.h"
#include "ui_text.h"
#include "util.h"
#include "version.h"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if defined(PS4DM_ORBIS) && defined(PS4DM_SYSSVC)
int32_t sceSystemServiceHideSplashScreen(void);
#endif

/* 0.16.56: the app has a launch picture (sce_sys/pic1*.png). The system keeps it over the app until the app says
 * so -- without this, the 0.0.77 test stayed on the picture instead of the app's screen (Kelvin, 20/12). Called once
 * the app's first picture is on the TV (so the black gap the picture covers is not shown), and by main as a fallback. */
void screen_hide_splash(const char *why)
{
    static int done;
    if (__atomic_exchange_n(&done, 1, __ATOMIC_SEQ_CST)) return;
#if defined(PS4DM_ORBIS) && defined(PS4DM_SYSSVC)
    int r = sceSystemServiceHideSplashScreen();
    log_line("screen: launch picture taken away %s (0x%x)", why, (unsigned)r);
#else
    (void)why;
#endif
}

static volatile int g_run;
static pthread_t g_th;
static int g_started, g_port;
static char g_try[300], g_off[300];
static long long g_t0;

/* 0.16.34 watch: the TV picture froze for minutes with nothing in the log (uptime stuck at "2 min 10 s",
 * 16/12; "screen: working" came 1-19 min late in every session). The thread notes where it is; the main
 * loop (screen_watch) says so when one step takes over 30 s, and again when it goes on. */
static const char *volatile g_stage = "";
static volatile long long g_stage_ms;

static void stage(const char *what)
{
    g_stage = what;
    g_stage_ms = now_ms();
}

void screen_watch(void)
{
    static long long told;
    static const char *told_stage;
    long long since = g_stage_ms, now = now_ms();
    const char *what = g_stage;
    if (!since || !what[0]) return;
    if (now - since > 30000) {
        if (!told || now - told > 120000) {
            log_line("screen: the picture is stuck: \"%s\" has taken %lld s", what, (now - since) / 1000);
            told = now;
            told_stage = what;
        }
    } else if (told) {
        log_line("screen: going again (it was stuck in \"%s\")", told_stage ? told_stage : "?");
        told = 0;
    }
}

#ifdef PS4DM_SCREEN
/* The build defines PS4DM_SCREEN only when the toolchain's video stub library is there and in the link. */
#define WEAK
int sceVideoOutOpen(int userId, int type, int index, const void *param) WEAK;
int sceVideoOutClose(int handle) WEAK;
void sceVideoOutSetBufferAttribute(void *attr, unsigned pixelFormat, unsigned tilingMode, unsigned aspectRatio, unsigned width, unsigned height,
                                   unsigned pitchInPixel) WEAK;
int sceVideoOutRegisterBuffers(int handle, int startIndex, void *const *addresses, int bufferNum, const void *attr) WEAK;
int sceVideoOutSubmitFlip(int handle, int bufferIndex, unsigned flipMode, int64_t flipArg) WEAK;
int sceVideoOutSetFlipRate(int handle, int rate) WEAK;
int sceKernelAllocateDirectMemory(int64_t searchStart, int64_t searchEnd, size_t length, size_t alignment, int type, int64_t *physAddrOut);
int sceKernelMapDirectMemory(void **addr, size_t length, int prot, int flags, int64_t directMemoryStart, size_t alignment);
size_t sceKernelGetDirectMemorySize(void);
#endif

/* 0.16.14: cable or Wi-Fi, and the Wi-Fi's name, for the TV's NETWORK card. libSceNetCtl is loaded at run
 * time and its functions found by name (like src/sce_dyn.c), so a console without it just shows nothing.
 * Asked again every 15 s: plugging a cable in or changing networks shows up without restarting the app. */
#ifdef PS4DM_ORBIS
int32_t sceKernelDlsym(int32_t handle, const char *symbol, void **address);
uint32_t sceKernelLoadStartModule(const char *, size_t, const void *, uint32_t, void *, void *);
typedef union { uint32_t device; char ssid[33]; char pad[256]; } netctl_info_t;
#ifdef PS4DM_NETCTL
int32_t sceNetCtlInit(void);
int32_t sceNetCtlGetInfo(int32_t code, void *info);
#endif /* OrbisNetCtlInfo: 256 bytes is its biggest member */
static void net_link(int *link, char *ssid, size_t n)
{
    static int loaded, init_ok, last_link = -1;
    static char last_ssid[34];
    static long long last_ms;
    static int32_t (*p_init)(void);
    static int32_t (*p_info)(int32_t, netctl_info_t *);
    long long now = now_ms();
    if (!loaded) {
        loaded = 1;
#ifdef PS4DM_NETCTL
        /* linked in (tools/build-ps4.sh): loading it at run time is refused inside the sandbox (0x80020002) */
        p_init = sceNetCtlInit;
        p_info = (int32_t (*)(int32_t, netctl_info_t *))sceNetCtlGetInfo;
        uint32_t h = 0;
#else
        uint32_t h = sceKernelLoadStartModule("/system/common/lib/libSceNetCtl.sprx", 0, 0, 0, 0, 0);
        if ((int32_t)h >= 0) {
            sceKernelDlsym((int32_t)h, "sceNetCtlInit", (void **)&p_init);
            sceKernelDlsym((int32_t)h, "sceNetCtlGetInfo", (void **)&p_info);
        }
#endif
        if (p_init && p_info) {
            int r = p_init();
            /* "already initialised" is fine; any other answer is logged, and the info is asked anyway: it is
             * the only way to learn whether that answer mattered */
            if (r != 0 && r != (int)0x80412102) log_line("screen: sceNetCtlInit answered 0x%x; asking for the network anyway", (unsigned)r);
            init_ok = 1;
        } else {
            log_line("screen: network info not available (libSceNetCtl 0x%x)", (unsigned)h);
        }
        last_ms = now - 20000;
    }
    if (init_ok && now - last_ms >= 15000) {
        last_ms = now;
        netctl_info_t info;
        memset(&info, 0, sizeof(info));
        int link_now = -1;
        char ssid_now[34] = "";
        static int logged_fail;
        int r = p_info(1 /* DEVICE */, &info);
        if (r == 0) link_now = info.device == 1 ? 1 : 0; /* 0 wired, 1 wireless */
        else if (!logged_fail++) log_line("screen: sceNetCtlGetInfo(device) answered 0x%x", (unsigned)r);
        if (link_now == 1) {
            memset(&info, 0, sizeof(info));
            r = p_info(6 /* SSID */, &info);
            if (r == 0) snprintf(ssid_now, sizeof(ssid_now), "%.32s", info.ssid);
            else if (logged_fail++ < 2) log_line("screen: sceNetCtlGetInfo(ssid) answered 0x%x", (unsigned)r);
        }
        if (link_now != last_link || strcmp(ssid_now, last_ssid))
            log_line("screen: connected by %s%s%s", link_now < 0 ? "?" : link_now ? "Wi-Fi" : "cable", ssid_now[0] ? " to " : "", ssid_now);
        last_link = link_now;
        snprintf(last_ssid, sizeof(last_ssid), "%s", ssid_now);
    }
    *link = last_link;
    snprintf(ssid, n, "%s", last_ssid);
}
#else
static void net_link(int *link, char *ssid, size_t n)
{
    const char *l = getenv("PS4DM_DEMO_LINK"); /* PC: "cable", or a Wi-Fi name, to see the TV card */
    *link = !l ? -1 : !strcmp(l, "cable") ? 0 : 1;
    snprintf(ssid, n, "%s", l && *link == 1 ? l : "");
}
#endif

static void collect(ui_state_t *s)
{
    dl_view_t v[UI_ROWS];
    memset(s, 0, sizeof(*s));
    {
        const char *lc = ui_lang_code();
        s->lang = !strcmp(lc, "pt") ? 1 : !strcmp(lc, "tr") ? 2 : 0;
    }
    snprintf(s->version, sizeof(s->version), "%s", PSDM_VERSION);
    stage("reading the address");
    s->have_ip = local_ipv4(s->ip, sizeof(s->ip));
    s->port = g_port;
    stage("reading the network (cable/Wi-Fi)");
    net_link(&s->link, s->ssid, sizeof(s->ssid));
    stage("reading the downloads");
    int nv = dl_screen_view(v, UI_ROWS, &s->total_dl, &s->active_dl, &s->total_speed);
    /* 0.16.38: what TorBox is still getting ready shows too, after the running downloads (before, the TV
     * showed nothing while TorBox fetched the file, and the page had no time left either) */
    stage("reading TorBox");
    tb_view_t tv[UI_ROWS];
    int nt = tb_screen_view(tv, UI_ROWS);
    s->total_dl += nt;
    int n = 0, vi = 0;
    for (; vi < nv && v[vi].state == 0 && n < UI_ROWS; vi++, n++) {
        ui_dl_t *r = &s->dl[n];
        snprintf(r->name, sizeof(r->name), "%s", v[vi].name);
        r->state = 0;
        r->size = v[vi].size;
        r->done = v[vi].done;
        r->speed = v[vi].speed;
        r->eta = v[vi].eta;
    }
    for (int t = 0; t < nt && n < UI_ROWS; t++, n++) {
        ui_dl_t *r = &s->dl[n];
        snprintf(r->name, sizeof(r->name), "%s", tv[t].name);
        r->state = tv[t].adding ? 6 : 5;
        r->size = tv[t].size;
        r->done = tv[t].size > 0 ? (long long)(tv[t].progress * (double)tv[t].size) : 0;
        r->speed = (double)tv[t].speed;
        r->eta = tv[t].speed > 0 && tv[t].size > r->done ? (tv[t].size - r->done) / tv[t].speed : -1;
    }
    for (; vi < nv && n < UI_ROWS; vi++, n++) {
        ui_dl_t *r = &s->dl[n];
        snprintf(r->name, sizeof(r->name), "%s", v[vi].name);
        r->state = v[vi].state;
        r->size = v[vi].size;
        r->done = v[vi].done;
        r->speed = v[vi].speed;
        r->eta = v[vi].eta;
        snprintf(r->err, sizeof(r->err), "%s", v[vi].err);
    }
    s->n_dl = n;
    /* 0.16.52: the errors on the TV in the TV's language (the code writes them in English) */
    for (int i = 0; i < n; i++)
        if (s->dl[i].err[0]) {
            char t[sizeof(s->dl[i].err)];
            err_tr(s->dl[i].err, t, sizeof(t), s->lang);
            memcpy(s->dl[i].err, t, sizeof(t));
        }
    stage("reading the file job");
    s->job_present = fs_job_view(s->job_op, sizeof(s->job_op), &s->job_state, s->job_cur, sizeof(s->job_cur), &s->job_done, &s->job_total, &s->job_eta);
    /* the daemon's job (an extraction, a copy to the USB...) when this app runs none: before 0.16.22 the TV
     * showed only the app's own jobs, so a handed-over extraction never had a bar there */
    if (!(s->job_present && s->job_state == 0)) {
        char op[16], cur[sizeof(s->job_cur)];
        int st;
        long long d, t, e;
        stage("reading the daemon's job");
        if (dl_daemon_job_view(op, sizeof(op), &st, cur, sizeof(cur), &d, &t, &e)) {
            s->job_present = 1;
            snprintf(s->job_op, sizeof(s->job_op), "%s", op);
            snprintf(s->job_cur, sizeof(s->job_cur), "%s", cur);
            s->job_state = st;
            s->job_done = d;
            s->job_total = t;
            s->job_eta = e;
        }
    }
    fs_main_space(&s->disk_free, &s->disk_total);
    stage("reading the settings");
    s->protected_page = settings_guard_on();
    if (s->protected_page) settings_code(s->pin, sizeof(s->pin));
    s->uptime_s = (now_ms() - g_t0) / 5000 * 5; /* in steps, so a quiet screen is not redrawn every second */
    s->dm = dl_daemon_diag(NULL, 0);
    stage("reading the update");
    {
        char file[160], gone[24];
        int st = upd_screen_view(s->upd_ver, sizeof(s->upd_ver), s->upd_err, sizeof(s->upd_err), file, sizeof(file));
        tvpad_view(gone, sizeof(gone), &s->upd_pad);
        if ((st == 1 || st == 3 || st == 5) && !strcmp(s->upd_ver, gone)) st = 0; /* hidden with O on the TV */
        s->upd = st;
        s->upd_pct = -1;
        if (s->upd_err[0]) {
            char t[sizeof(s->upd_err)];
            err_tr(s->upd_err, t, sizeof(t), s->lang);
            memcpy(s->upd_err, t, sizeof(t));
        }
        if (st) { /* the release text, as on the page; the d-pad scrolls it */
            upd_notes_view(s->upd_notes, sizeof(s->upd_notes));
            int rows = UI_NOTES_ROWS - (st == 2 ? 1 : 0);
            tvpad_scroll_max(ui_notes_lines(s->upd_notes) - rows);
            s->upd_scroll = tvpad_scroll();
            const char *env = getenv("PS4DM_TV_SCROLL"); /* the PC, for a look at a scrolled card */
            if (env) s->upd_scroll = atoi(env);
        }
        for (int i = 0; st == 2 && i < nv; i++)
            if (!strcmp(v[i].name, file) && v[i].size > 0) s->upd_pct = (int)(v[i].done * 100 / v[i].size);
    }
}

#ifdef PS4DM_SCREEN
static void touch(const char *path)
{
    FILE *f = fopen(path, "w");
    if (f) fclose(f);
}
#endif

#ifdef PS4DM_SCREEN
#define BUFS 2

static void *screen_thread(void *arg)
{
    (void)arg;
    const size_t px_bytes = (size_t)UI_W * UI_H * 4;
    const size_t map_size = ((px_bytes * BUFS) + 0x1fffff) & ~(size_t)0x1fffff;
    touch(g_try); /* if the next lines crash the app, the next start finds this file and keeps the screen off */
    int64_t phys = 0;
    void *base = NULL;
    int r = sceKernelAllocateDirectMemory(0, (int64_t)sceKernelGetDirectMemorySize(), map_size, 0x200000, 3, &phys);
    if (r != 0) {
        log_line("screen: video memory not available (0x%x)", (unsigned)r);
        unlink(g_try);
        return NULL;
    }
    r = sceKernelMapDirectMemory(&base, map_size, 0x33, 0, phys, 0x200000);
    if (r != 0 || !base) {
        log_line("screen: video memory not mapped (0x%x)", (unsigned)r);
        unlink(g_try);
        return NULL;
    }
    int h = sceVideoOutOpen(255, 0, 0, NULL);
    if (h < 0) {
        log_line("screen: video output not opened (0x%x)", (unsigned)h);
        unlink(g_try);
        return NULL;
    }
    uint8_t attr[256] __attribute__((aligned(16)));
    memset(attr, 0, sizeof(attr));
    sceVideoOutSetBufferAttribute(attr, 0x80000000u, 1 /* linear */, 0, UI_W, UI_H, UI_W);
    void *addr[BUFS];
    for (int i = 0; i < BUFS; i++) addr[i] = (uint8_t *)base + (size_t)i * px_bytes;
    ui_state_t *st = malloc(sizeof(*st));
    if (!st) {
        unlink(g_try);
        return NULL;
    }
    collect(st);
    for (int i = 0; i < BUFS; i++) ui_draw((uint32_t *)addr[i], UI_W, st);
    r = sceVideoOutRegisterBuffers(h, 0, addr, BUFS, attr);
    if (r != 0) {
        log_line("screen: buffers not registered (0x%x)", (unsigned)r);
        unlink(g_try);
        free(st);
        return NULL;
    }
    sceVideoOutSetFlipRate(h, 0);
    log_line("screen: %dx%d, %d buffers", UI_W, UI_H, BUFS);
    int cur = 0, cleared = 0;
    ui_state_t *prev = malloc(sizeof(*prev));
    if (!prev) {
        unlink(g_try);
        free(st);
        return NULL;
    }
    memcpy(prev, st, sizeof(*st));
    stage("showing the first picture (flip)");
    r = sceVideoOutSubmitFlip(h, cur, 1, 0);
    log_line("screen: first picture sent (0x%x)", (unsigned)r);
    screen_hide_splash("(the app's screen is on)");
    long long t_first = now_ms(), t_beat = t_first;
    long frames = 1;
    long long t_collect = 0;
    while (g_run) {
        long long t0 = now_ms();
        stage("waiting");
        /* 0.16.52: with the update card up, the scroll is looked at every 50 ms (the rest every 500 ms, as before) */
        sleep_ms(prev->upd ? 50 : 500);
        long long t1 = now_ms();
        if (t1 - t0 > 3000) log_line("screen: a 500 ms sleep took %lld ms", t1 - t0);
        if (now_ms() - t_beat > 600000) {
            t_beat = now_ms();
            log_line("screen: still running (%ld pictures)", frames);
        }
        if (!cleared && now_ms() - t_first > 3000) {
            unlink(g_try); /* it went on working for 3 seconds: the screen is fine */
            cleared = 1;
            log_line("screen: working");
        }
        if (prev->upd && now_ms() - t_collect < 500) {
            memcpy(st, prev, sizeof(*st)); /* only the scroll can have moved */
            st->upd_scroll = tvpad_scroll();
            if (st->upd_scroll == prev->upd_scroll) continue;
        } else {
            collect(st);
            t_collect = now_ms();
        }
        /* PS4 menus felt slow with the app open (reports 0.16.6-0.16.12): this thread must stay light --
         * cached numbers only, nothing that can block. Say so when reading the state is not quick. */
        if (now_ms() - t1 > 200) log_line("screen: reading the state took %lld ms", now_ms() - t1);
        if (!memcmp(st, prev, sizeof(*st))) continue; /* nothing new to show: no redraw */
        memcpy(prev, st, sizeof(*st));
        cur ^= 1;
        long long t2 = now_ms();
        stage("drawing");
        ui_draw((uint32_t *)addr[cur], UI_W, st);
        stage("showing the picture (flip)");
        sceVideoOutSubmitFlip(h, cur, 1, 0);
        frames++;
        {
            /* a slow redraw takes CPU from the PS4's own menus: log it (at most once a minute) */
            static long long told;
            long long took = now_ms() - t2;
            if (took > 150 && now_ms() - told > 60000) {
                log_line("screen: drawing one picture took %lld ms", took);
                told = now_ms();
            }
        }
    }
    free(prev);
    free(st);
    return NULL;
}
#else
/* A PC: no video, but the picture can go to a file for a look. */
static void *screen_thread(void *arg)
{
    (void)arg;
    const char *dump = getenv("PS4DM_SCREEN_DUMP");
    if (!dump || !dump[0]) return NULL;
    uint32_t *px = malloc((size_t)UI_W * UI_H * 4);
    ui_state_t *st = malloc(sizeof(*st));
    if (!px || !st) {
        free(px);
        free(st);
        return NULL;
    }
    while (g_run) {
        collect(st);
        ui_draw(px, UI_W, st);
        FILE *f = fopen(dump, "wb");
        if (f) {
            fprintf(f, "P6\n%d %d\n255\n", UI_W, UI_H);
            for (long i = 0; i < (long)UI_W * UI_H; i++) {
                unsigned char rgb[3] = { (unsigned char)(px[i] >> 16), (unsigned char)(px[i] >> 8), (unsigned char)px[i] };
                fwrite(rgb, 1, 3, f);
            }
            fclose(f);
        }
        for (int i = 0; i < 10 && g_run; i++) sleep_ms(100);
    }
    free(px);
    free(st);
    return NULL;
}
#endif

void screen_start(const char *state_dir, int port)
{
    g_port = port;
    g_t0 = now_ms();
    snprintf(g_try, sizeof(g_try), "%s/screen.try", state_dir);
    snprintf(g_off, sizeof(g_off), "%s/screen.off", state_dir);
#ifdef PS4DM_SCREEN
    if (access(g_try, F_OK) == 0) { /* the last start did not reach a working screen */
        touch(g_off);
        unlink(g_try);
        log_line("screen: the last start did not finish, so the screen is off. Delete %s to try again", g_off);
    }
    if (access(g_off, F_OK) == 0) {
        log_line("screen: off (delete %s to turn it on)", g_off);
        return;
    }
#endif
    g_run = 1;
    if (thread_start(&g_th, screen_thread, NULL, "screen")) {
        g_started = 1;
        tvpad_start(); /* the controller for the TV's update card: only with a screen to show it on */
    } else g_run = 0;
}

void screen_stop(void)
{
    tvpad_stop();
    g_run = 0;
    if (g_started) {
        pthread_join(g_th, NULL);
        g_started = 0;
    }
}
