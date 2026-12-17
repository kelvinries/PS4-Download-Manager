#include "ui_text.h"

#ifdef __PROSPERO__
int sceSystemServiceParamGetInt(int param_id, int *value);
#define SYSTEM_PARAM_LANG 1
#endif

enum { LANG_EN, LANG_PT, LANG_COUNT };

static const char *const k_codes[LANG_COUNT] = { "en", "pt" };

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
        [UI_STOPPED] = "PS4 Download Manager parou",
        [UI_CRASH] = "PS4 Download Manager parou por um erro (sinal %d). Log: /data/ps4dm/ps4dm.txt",
    },
};

static int console_lang(void)
{
    static int lang = -1;
#ifdef __PROSPERO__
    int system_lang;
    /* Portugal (7) and Brazil (17) */
    if (lang < 0)
        lang = sceSystemServiceParamGetInt(SYSTEM_PARAM_LANG, &system_lang) == 0 && (system_lang == 7 || system_lang == 17)
                   ? LANG_PT : LANG_EN;
#elif defined(PS4DM_ORBIS)
    /* the console's language cannot be read here: Portuguese, for whoever this build is for */
    if (lang < 0) lang = LANG_PT;
#else
    if (lang < 0) lang = LANG_EN;
#endif
    return lang;
}

const char *ui_text(ui_msg_t msg)
{
    return k_text[console_lang()][msg];
}

const char *ui_lang_code(void)
{
    return k_codes[console_lang()];
}
