#include "ui_text.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#if defined(__PROSPERO__) || defined(PS4DM_SYSSVC)
int sceSystemServiceParamGetInt(int param_id, int *value);
#define SYSTEM_PARAM_LANG 1
#endif

enum { LANG_EN, LANG_PT, LANG_TR, LANG_COUNT };

static const char *const k_codes[LANG_COUNT] = { "en", "pt", "tr" };

static const char *const k_text[LANG_COUNT][UI_COUNT] = {
    [LANG_EN] = {
        [UI_RUNNING] = "PS4 Download Manager %s running. Connect the PS4 to a network to open the page",
        [UI_RUNNING_IP] = "PS4 Download Manager %s running. Open http://%s:%d on your phone or PC",
        [UI_DL_STARTED] = "Downloading %s",
        [UI_DL_DONE] = "Download finished: %s",
        [UI_DL_FAILED] = "Download failed: %s. See why on the page",
        [UI_EXTRACT_DONE] = "Extraction finished: %s",
        [UI_EXTRACT_FAILED] = "Extraction failed: %s. See why on the page",
        [UI_PKG_DONE] = "Installed: %s",
        [UI_PKG_FAILED] = "Installation failed: %s. See why on the page",
        [UI_NEED_PW] = "%s needs its password: extract it in Files. Its updates and DLCs wait",
        [UI_WAIT_GAME] = "%s waits for its game, whose download is paused or failed: resume it, or remove it from the list",
        [UI_STOPPED] = "PS4 Download Manager stopped",
        [UI_CRASH] = "PS4 Download Manager stopped by an error (signal %d). Log: /data/ps4dm/ps4dm.txt",
    },
    [LANG_PT] = {
        [UI_RUNNING] = "PS4 Download Manager %s ativo. Conecte o PS4 a uma rede para abrir a pagina",
        [UI_RUNNING_IP] = "PS4 Download Manager %s ativo. Abra http://%s:%d no celular ou PC",
        [UI_DL_STARTED] = "Baixando %s",
        [UI_DL_DONE] = "Download concluido: %s",
        [UI_DL_FAILED] = "Download falhou: %s. Veja o motivo na pagina",
        [UI_EXTRACT_DONE] = "Extracao concluida: %s",
        [UI_EXTRACT_FAILED] = "Extracao falhou: %s. Veja o motivo na pagina",
        [UI_PKG_DONE] = "Instalado: %s",
        [UI_PKG_FAILED] = "Instalacao falhou: %s. Veja o motivo na pagina",
        [UI_NEED_PW] = "%s precisa de senha: extraia em Arquivos. Os updates e DLCs dele esperam",
        [UI_WAIT_GAME] = "%s espera o jogo, cujo download esta pausado ou falhou: retome-o ou remova-o da lista",
        [UI_STOPPED] = "PS4 Download Manager parou",
        [UI_CRASH] = "PS4 Download Manager parou por um erro (sinal %d). Log: /data/ps4dm/ps4dm.txt",
    },
    [LANG_TR] = {
        [UI_RUNNING] = "PS4 Download Manager %s calisiyor. Sayfayi acmak icin PS4'u bir aga baglayin",
        [UI_RUNNING_IP] = "PS4 Download Manager %s calisiyor. Telefon veya PC'de http://%s:%d adresini acin",
        [UI_DL_STARTED] = "Indiriliyor: %s",
        [UI_DL_DONE] = "Indirme tamamlandi: %s",
        [UI_DL_FAILED] = "Indirme basarisiz: %s. Nedenini sayfadan gorun",
        [UI_EXTRACT_DONE] = "Cikarma tamamlandi: %s",
        [UI_EXTRACT_FAILED] = "Cikarma basarisiz: %s. Nedenini sayfadan gorun",
        [UI_PKG_DONE] = "Kuruldu: %s",
        [UI_PKG_FAILED] = "Kurulum basarisiz: %s. Nedenini sayfadan gorun",
        [UI_NEED_PW] = "%s sifre istiyor: Dosyalar'da cikarin. Guncellemeleri ve DLC'leri bekliyor",
        [UI_WAIT_GAME] = "%s oyununu bekliyor; oyunun indirmesi duraklatildi veya basarisiz: devam ettirin ya da listeden kaldirin",
        [UI_STOPPED] = "PS4 Download Manager durduruldu",
        [UI_CRASH] = "PS4 Download Manager bir hata nedeniyle durdu (sinyal %d). Log: /data/ps4dm/ps4dm.txt",
    },
};

/* 0.16.54: the language of the TV, the notifications and the page.
 * The file <state>/ui_lang.txt holds "<choice> <system>": the choice made on the page ("pt", "en", "tr" or "auto")
 * and the console's own language, which only the app can read (the daemon has no system service). Both
 * processes read it, at most every 2 s, so a change on the page reaches the TV and the daemon's notices. */
static char g_lang_path[320];
static int g_sys_lang = -1;   /* the console's language, read once */
static int g_lang = -1;       /* in use now */
static time_t g_lang_read;

static int code_lang(const char *c)
{
    if (!strncmp(c, "pt", 2)) return LANG_PT;
    if (!strncmp(c, "tr", 2)) return LANG_TR;
    if (!strncmp(c, "en", 2)) return LANG_EN;
    return -1;
}

static int system_lang(void)
{
    if (g_sys_lang >= 0) return g_sys_lang;
#if defined(__PROSPERO__) || defined(PS4DM_SYSSVC)
    int v = -1;
    /* Portugal (7), Brazil (17), Turkey (19) */
    if (sceSystemServiceParamGetInt(SYSTEM_PARAM_LANG, &v) == 0)
        g_sys_lang = (v == 7 || v == 17) ? LANG_PT : (v == 19) ? LANG_TR : LANG_EN;
#endif
    return g_sys_lang;
}

static const char *lang_name(int lang)
{
    return (lang >= 0 && lang < LANG_COUNT) ? k_codes[lang] : "auto";
}

static void read_lang_file(int *choice, int *sys)
{
    *choice = -1;
    *sys = -1;
    if (!g_lang_path[0]) return;
    FILE *f = fopen(g_lang_path, "r");
    if (!f) return;
    char a[8] = "", b[8] = "";
    if (fscanf(f, "%7s %7s", a, b) < 1) a[0] = 0;
    fclose(f);
    *choice = code_lang(a);
    *sys = code_lang(b);
}

static void write_lang_file(const char *choice)
{
    if (!g_lang_path[0]) return;
    int sys = system_lang();
    char tmp[340];
    snprintf(tmp, sizeof(tmp), "%s.tmp", g_lang_path);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "%s %s\n", choice, (sys >= 0 && sys < LANG_COUNT) ? k_codes[sys] : "-");
    fclose(f);
    rename(tmp, g_lang_path);
}

static int console_lang(void)
{
    time_t now = time(NULL);
    if (g_lang < 0 || (g_lang_path[0] && now - g_lang_read >= 2)) {
        g_lang_read = now;
        int choice, sys;
        read_lang_file(&choice, &sys);
        int lang = choice >= 0 ? choice : system_lang() >= 0 ? system_lang() : sys;
#if defined(PS4DM_ORBIS) || defined(__PROSPERO__)
        if (lang < 0) lang = LANG_PT; /* nothing known: the old behaviour, Portuguese */
#else
        if (lang < 0) lang = LANG_EN;
#endif
        g_lang = lang;
    }
    return g_lang;
}

void ui_lang_init(const char *state_dir)
{
    snprintf(g_lang_path, sizeof(g_lang_path), "%s/ui_lang.txt", state_dir);
    g_lang = -1;
    if (system_lang() < 0) return; /* the daemon: it only reads */
    int choice, sys;
    read_lang_file(&choice, &sys);
    if (sys != g_sys_lang || choice < 0) /* tell the daemon the console's language */
        write_lang_file(lang_name(choice));
}

int ui_lang_set(const char *choice)
{
    if (strcmp(choice, "pt") && strcmp(choice, "en") && strcmp(choice, "tr") && strcmp(choice, "auto")) return 0;
    write_lang_file(choice);
    g_lang = -1;
    return 1;
}

const char *ui_lang_choice(void)
{
    int choice, sys;
    read_lang_file(&choice, &sys);
    return lang_name(choice);
}

const char *ui_text(ui_msg_t msg)
{
    return k_text[console_lang()][msg];
}

const char *ui_lang_code(void)
{
    return k_codes[console_lang()];
}
