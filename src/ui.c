#include "ui.h"
#include "dl.h"

/* One copy of the letters and of the update's text for all the themes: each ui_*.c had its own (0.0.140: 8 x 140 KB) */
#if defined(UI_THEME) && UI_THEME
#define FONT_W 16
#define FONT_H 32
#define FONT_N 167
extern const unsigned short font_cp[FONT_N];
extern const unsigned char font_px[FONT_N][FONT_W * FONT_H];
#else
#include "font_data.h"
#endif
#include "qr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* ---- colours (0xAARRGGBB) */
/* The themes (src/theme.h): ui_anime.c, ui_ouro.c, ui_azul.c, ui_aurora.c, ui_rubi.c, ui_painel.c and ui_ondas.c include this file again with UI_THEME 1 to 7, each with
 * its colours and its own main screen. Without it this is the Classic (src/ui_classico.h), and ui_draw() hands over to the others. */
#ifndef UI_THEME
#define UI_THEME 0
#endif
#if UI_THEME
extern uint32_t *ui_base, *ui_still, *ui_work;
extern int ui_own;
#else
uint32_t *ui_base, *ui_still, *ui_work; /* the themes' kept pictures (8 MB each), of the theme in ui_own */
int ui_own = -1;
void ui_draw_anime(uint32_t *px, int pitch, const ui_state_t *s);
void ui_draw_ouro(uint32_t *px, int pitch, const ui_state_t *s);
void ui_draw_azul(uint32_t *px, int pitch, const ui_state_t *s);
void ui_draw_aurora(uint32_t *px, int pitch, const ui_state_t *s);
void ui_draw_rubi(uint32_t *px, int pitch, const ui_state_t *s);
void ui_draw_painel(uint32_t *px, int pitch, const ui_state_t *s);
void ui_draw_ondas(uint32_t *px, int pitch, const ui_state_t *s);
#endif
#if UI_THEME == 1
#define ui_draw ui_draw_anime
#define C_BG1   0x140a18
#define C_BG2   0x2a1626
#define C_CARD  0x2c192e
#define C_EDGE  0xb07a34
#define C_TEXT  0xffffff
#define C_DIM   0xecdcc9
#define C_ACC   0xffb52e
#define C_ACC2  0xffdf74
#define C_GREEN 0xa8f0b4
#define C_RED   0xffb0a0
#define C_AMBER 0xffd98a
#define C_TRACK 0x4a2c34
#elif UI_THEME == 2
#define ui_draw ui_draw_ouro
#define C_BG1   0x0a0806
#define C_BG2   0x1a140b
#define C_CARD  0x1a150d
#define C_EDGE  0x7a5c22
#define C_TEXT  0xfff6e0
#define C_DIM   0xd6c398
#define C_ACC   0xd99a2b
#define C_ACC2  0xffe9a8
#define C_GREEN 0xa8e6a0
#define C_RED   0xffa28c
#define C_AMBER 0xffd46a
#define C_TRACK 0x3a2e18
#elif UI_THEME == 3
#define ui_draw ui_draw_azul
#define C_BG1   0x02060e
#define C_BG2   0x03285c
#define C_CARD  0x030f26
#define C_EDGE  0x7fa9e6
#define C_TEXT  0xffffff
#define C_DIM   0xc2d6f6
#define C_ACC   0x2f86ff
#define C_ACC2  0x9ccaff
#define C_GREEN 0x8ff0c8
#define C_RED   0xffb0b0
#define C_AMBER 0xffd98a
#define C_TRACK 0x12315f
#elif UI_THEME == 4
#define ui_draw ui_draw_aurora
#define C_BG1   0x000000
#define C_BG2   0x0a0614
#define C_CARD  0x07070f
#define C_EDGE  0x4a45f5
#define C_TEXT  0xffffff
#define C_DIM   0xb7c0e6
#define C_ACC   0x2a86ff
#define C_ACC2  0xa84ff5
#define C_GREEN 0x86f5cc
#define C_RED   0xff9dac
#define C_AMBER 0xffd58a
#define C_TRACK 0x1c1f3c
#elif UI_THEME == 5
#define ui_draw ui_draw_rubi
#define C_BG1   0x2b0410
#define C_BG2   0x64203a
#define C_CARD  0x3c0614
#define C_EDGE  0xb73059
#define C_TEXT  0xfff4f0
#define C_DIM   0xf3ccd6
#define C_ACC   0xff7ba3
#define C_ACC2  0xf9e0db
#define C_GREEN 0xb8f2d2
#define C_RED   0xffb3a8
#define C_AMBER 0xffdf9c
#define C_TRACK 0x761735
#elif UI_THEME == 6
#define ui_draw ui_draw_painel
#define C_BG1   0x050a14
#define C_BG2   0x0c1422
#define C_CARD  0x0c1422
#define C_EDGE  0x3c5f9c
#define C_TEXT  0xf4f8ff
#define C_DIM   0xb3c2dc
#define C_ACC   0x2b86ff
#define C_ACC2  0x6cc0ff
#define C_GREEN 0x5cf0a0
#define C_RED   0xff9a9a
#define C_AMBER 0xffd060
#define C_TRACK 0x14233f
#elif UI_THEME == 7
#define ui_draw ui_draw_ondas
#define C_BG1   0x01071c
#define C_BG2   0x04206a
#define C_CARD  0x04112e
#define C_EDGE  0x4a86e0
#define C_TEXT  0xf5f9ff
#define C_DIM   0xbccdec
#define C_ACC   0x2f8cff
#define C_ACC2  0x7ccaff
#define C_GREEN 0x6cf0b0
#define C_RED   0xff9a9a
#define C_AMBER 0xffcf4a
#define C_TRACK 0x0c2458
#else
#define C_BG1   0x04050d
#define C_BG2   0x0e2450
#define C_CARD  0x0f1640
#define C_EDGE  0x35479c
#define C_TEXT  0xffffff
#define C_DIM   0xb7c1ea
#define C_ACC   0x3fa2ff
#define C_ACC2  0x9a5cff
#define C_GREEN 0x35dd94
#define C_RED   0xff8b8b
#define C_AMBER 0xffc14d
#define C_TRACK 0x1b2054
#endif

typedef struct {
    uint32_t *px;
    int pitch;
} cv_t;

static float fsqrt(float v) /* no libm needed on the console */
{
    if (v <= 0) return 0;
    float x = v > 1 ? v : 1;
    for (int i = 0; i < 12; i++) x = 0.5f * (x + v / x);
    return x;
}

static uint32_t mix(uint32_t a, uint32_t b, int t) /* t 0..255 of b */
{
    uint32_t r = (((a >> 16) & 255) * (255 - t) + ((b >> 16) & 255) * t) / 255;
    uint32_t g = (((a >> 8) & 255) * (255 - t) + ((b >> 8) & 255) * t) / 255;
    uint32_t bl = ((a & 255) * (255 - t) + (b & 255) * t) / 255;
    return 0xff000000u | r << 16 | g << 8 | bl;
}

static void blend(cv_t *c, int x, int y, uint32_t col, int a)
{
    if (x < 0 || y < 0 || x >= UI_W || y >= UI_H || a <= 0) return;
    uint32_t *p = &c->px[y * c->pitch + x];
    *p = a >= 255 ? (0xff000000u | col) : mix(*p, col, a);
}

static void rect(cv_t *c, int x, int y, int w, int h, uint32_t col)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) blend(c, i, j, col, 255);
}

/* Rounded rectangle with soft edges; colour from f(row) when grad is set (top to bottom colours a, b) */
static void rrect_g(cv_t *c, int x, int y, int w, int h, int r, uint32_t a, uint32_t b, int horizontal)
{
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            float cx = i < r ? r - i - 0.5f : (i >= w - r ? i - (w - r) + 0.5f : 0), cy = j < r ? r - j - 0.5f : (j >= h - r ? j - (h - r) + 0.5f : 0);
            float cov = 1;
            if (cx > 0 && cy > 0) {
                float d = fsqrt(cx * cx + cy * cy);
                cov = (float)r - d + 0.5f;
                cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
            }
            int t = horizontal ? (w > 1 ? i * 255 / (w - 1) : 0) : (h > 1 ? j * 255 / (h - 1) : 0);
            blend(c, x + i, y + j, mix(a, b, t), (int)(cov * 255));
        }
}

static void rrect(cv_t *c, int x, int y, int w, int h, int r, uint32_t col) { rrect_g(c, x, y, w, h, r, col, col, 0); }

__attribute__((unused)) static void card(cv_t *c, int x, int y, int w, int h)
{
    rrect(c, x, y, w, h, 22, C_EDGE);
    rrect(c, x + 2, y + 2, w - 4, h - 4, 20, C_CARD);
}

/* ---- text */
static int glyph_of(unsigned cp)
{
    int lo = 0, hi = FONT_N - 1;
    /* font_cp is ascending for ASCII, then not sorted: linear for the tail */
    if (cp >= 32 && cp < 127) return (int)cp - 32;
    for (int i = 95; i < FONT_N; i++)
        if (font_cp[i] == cp) return i;
    (void)lo;
    (void)hi;
    return '?' - 32;
}

static unsigned next_cp(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned cp = *p;
    int extra = 0;
    if (cp >= 0xf0) { cp &= 7; extra = 3; }
    else if (cp >= 0xe0) { cp &= 15; extra = 2; }
    else if (cp >= 0xc0) { cp &= 31; extra = 1; }
    p++;
    while (extra-- > 0 && (*p & 0xc0) == 0x80) cp = cp << 6 | (*p++ & 63);
    *s = (const char *)p;
    return cp;
}

/* Draws one glyph at scale sc (1..3), nearest neighbour */
static void draw_glyph(cv_t *c, int x, int y, int g, int sc, uint32_t col)
{
    const unsigned char *px = font_px[g];
    for (int j = 0; j < FONT_H; j++)
        for (int i = 0; i < FONT_W; i++) {
            int a = px[j * FONT_W + i];
            if (!a) continue;
            for (int v = 0; v < sc; v++)
                for (int u = 0; u < sc; u++) blend(c, x + i * sc + u, y + j * sc + v, col, a);
        }
}

static int text_cols(const char *s)
{
    int n = 0;
    while (*s) {
        next_cp(&s);
        n++;
    }
    return n;
}

/* Draws s, cut with "…" so that it fits maxw pixels. Returns the pixel width drawn. */
static int text(cv_t *c, int x, int y, const char *s, int sc, uint32_t col, int maxw)
{
    int cell = FONT_W * sc, cols = text_cols(s), fit = maxw > 0 ? maxw / cell : 1 << 20;
    int n = 0;
    while (*s) {
        unsigned cp = next_cp(&s);
        if (cols > fit && n == fit - 1) {
            draw_glyph(c, x + n * cell, y, glyph_of(0x2026), sc, col);
            n++;
            break;
        }
        draw_glyph(c, x + n * cell, y, glyph_of(cp), sc, col);
        n++;
    }
    return n * cell;
}

static void text_right(cv_t *c, int xr, int y, const char *s, int sc, uint32_t col)
{
    text(c, xr - text_cols(s) * FONT_W * sc, y, s, sc, col, 0);
}

/* ---- formatting */
static void fmt_bytes(double b, char *o, size_t n)
{
    if (b < 0) b = 0;
    /* decimal units, like the PS4's own storage screen and the free-space line (0.16.21) */
    if (b >= 1e9) snprintf(o, n, "%.2f GB", b / 1e9);
    else if (b >= 1e6) snprintf(o, n, "%.1f MB", b / 1e6);
    else if (b >= 1e3) snprintf(o, n, "%.0f KB", b / 1e3);
    else snprintf(o, n, "%.0f B", b);
}

static void fmt_time(long long s, char *o, size_t n, int pt)
{
    if (s >= 3600) snprintf(o, n, "%lld h %lld min", s / 3600, (s % 3600) / 60);
    else if (s >= 600) snprintf(o, n, "%lld min", s / 60);
    else if (s >= 60) snprintf(o, n, "%lld min %lld s", s / 60, s % 60); /* under 10 min: the seconds too (0.16.21) */
    else snprintf(o, n, pt ? "%lld s" : "%lld s", s);
}

/* 0.0.106: the install errors we know, in a few words after the code (the page says more) */
static const char *inst_why(unsigned e, int lang)
{
    if (e == 0x80F00612u)
        return lang == 1 ? "  ·  não combina com o jogo instalado" : lang == 2 ? "  ·  kurulu oyunla uyuşmuyor" : "  ·  does not match the installed game";
    if (e == 0x80990015u || e == 0x80990088u)
        return lang == 1 ? "  ·  já deve estar instalado" : lang == 2 ? "  ·  zaten kurulu olabilir" : "  ·  probably installed already";
    if (e == 0xD1C0000Eu) return lang == 1 ? "  ·  a DLC precisa do jogo antes" : lang == 2 ? "  ·  önce oyunu kurun" : "  ·  the DLC needs the game first";
    return "";
}

/* ---- strings */
typedef struct {
    const char *pt, *en, *tr;
} str_t;

enum { S_TITLE, S_OPEN, S_SCAN, S_STEP1, S_STEP2, S_STEP3, S_NET, S_ONLINE, S_OFFLINE, S_NOIP, S_ACTIVE, S_SPEED, S_DOWNLOADS, S_NONE, S_NONE2,
       S_QUEUED, S_PAUSED, S_FAILED, S_DONE, S_FOOT, S_UP, S_EXTRACT, S_COPY, S_MOVE, S_DELETE, S_JOBDONE, S_JOBFAIL, S_JOBCANCEL, S_INSTALLING, S_INSTALLED, S_INST_QUEUE, S_PW_WAIT, S_PW_HOW, S_PW_MORE, S_ADDR, S_PORT, S_STATUS, S_MORE, S_PIN, S_DISK, S_FREE, S_USED, S_TB_PREP, S_TB_ADD,
       S_AP_HINT, S_AP_T, S_AP_TEXT, S_AP_1, S_AP_2, S_AP_3, S_AP_CLOSE,
       S_U_NEW, S_U_HAVE, S_U_DL, S_U_READY, S_U_READY2, S_U_INST, S_U_INST2, S_U_ERR, S_U_GET, S_U_LATER, S_U_INSTALL, S_U_RETRY, S_U_NOPAD, S_U_WAIT, S_U_PREP, S_U_PREP2, S_U_SCROLL, S_U_FALLBACK,
       S_DM_NO_IP, S_DM_NO_GOLDHEN, S_DM_SEND, S_DM_NOT_STARTED, S_DM_STOPPED, S_DM_LATE, S_DM_NO_ELF, S_REST };
static const str_t T[] = {
    [S_TITLE] = { "PS4 Download Manager", "PS4 Download Manager", "PS4 Download Manager" },
    [S_OPEN] = { "ABRA NO CELULAR OU NO PC", "OPEN ON YOUR PHONE OR PC", "TELEFON VEYA PC'DE AÇIN" },
    [S_SCAN] = { "Aponte a câmera para o QR code", "Point the camera at the QR code", "Kamerayı QR koda tutun" },
    /* 0.16.54: when the background service is not running (it replaces the QR line) */
    [S_DM_NO_IP] = { "Sem serviço de fundo: o PS4 estava sem rede", "No background service: the PS4 had no network", "Arka plan servisi yok: PS4 ağa bağlı değildi" },
    [S_DM_NO_GOLDHEN] = { "Sem serviço de fundo: o GoldHEN (porta 9090) não respondeu", "No background service: GoldHEN (port 9090) did not answer", "Arka plan servisi yok: GoldHEN (port 9090) yanıt vermedi" },
    [S_DM_SEND] = { "Sem serviço de fundo: o envio ao GoldHEN falhou", "No background service: sending it to GoldHEN failed", "Arka plan servisi yok: GoldHEN'e gönderim başarısız" },
    [S_DM_NOT_STARTED] = { "Sem serviço de fundo: ele não iniciou. Veja na página", "No background service: it did not start. See the page", "Arka plan servisi yok: başlatılamadı. Sayfaya bakın" },
    [S_DM_STOPPED] = { "Sem serviço de fundo: ele parou. Veja na página", "No background service: it stopped. See the page", "Arka plan servisi yok: durdu. Sayfaya bakın" },
    [S_DM_LATE] = { "O serviço de fundo abriu depois: abra o app de novo", "The background service started late: reopen the app", "Arka plan servisi geç başladı: uygulamayı yeniden açın" },
    [S_DM_NO_ELF] = { "Sem serviço de fundo nesta versão", "No background service in this build", "Bu sürümde arka plan servisi yok" },
    /* 0.0.120 (Kelvin): always on the TV -- in rest mode the PS4 stops GoldHEN's payloads, and the downloads with them */
    [S_REST] = { "Não use o modo repouso enquanto baixa", "Don't use rest mode while downloading", "İndirirken dinlenme modunu kullanmayın" },
    [S_STEP1] = { "1  Fique na mesma rede", "1  Join the same network", "1  Aynı ağa bağlanın" },
    [S_STEP2] = { "2  Abra o endereço acima", "2  Open the address above", "2  Yukarıdaki adresi açın" },
    [S_STEP3] = { "3  Cole o link e baixe", "3  Paste a link, tap Get", "3  Linki yapıştır, indir" },
    [S_NET] = { "REDE", "NETWORK", "AĞ" },
    [S_ONLINE] = { "Online", "Online", "Çevrimiçi" },
    [S_OFFLINE] = { "Sem rede", "No network", "Ağ yok" },
    [S_NOIP] = { "Conecte o PS4 à rede para abrir a página", "Connect the PS4 to a network to open the page", "Sayfayı açmak için PS4'ü ağa bağlayın" },
    [S_ACTIVE] = { "Downloads ativos", "Active downloads", "Etkin indirmeler" },
    [S_SPEED] = { "Velocidade total", "Total speed", "Toplam hız" },
    [S_DOWNLOADS] = { "DOWNLOADS", "DOWNLOADS", "İNDİRMELER" },
    [S_NONE] = { "Nenhum download ainda", "No downloads yet", "Henüz indirme yok" },
    [S_NONE2] = { "Cole um link na página para começar", "Paste a link on the page to start", "Başlamak için sayfaya bağlantı yapıştırın" },
    [S_QUEUED] = { "na fila", "queued", "sırada" },
    [S_PAUSED] = { "pausado", "paused", "duraklatıldı" },
    [S_FAILED] = { "falhou", "failed", "başarısız" },
    [S_DONE] = { "concluído", "done", "tamamlandı" },
    [S_FOOT] = { "Aperte o botão PS para voltar ao menu: o app continua trabalhando em segundo plano.", "Press the PS button to go back to the menu: the app keeps working in the background.", "Menüye dönmek için PS düğmesine basın: uygulama arka planda çalışmaya devam eder." },
    [S_UP] = { "Ligado há", "Up for", "Çalışma süresi" },
    [S_EXTRACT] = { "Extraindo", "Extracting", "Çıkarılıyor" },
    [S_COPY] = { "Copiando", "Copying", "Kopyalanıyor" },
    [S_MOVE] = { "Movendo", "Moving", "Taşınıyor" },
    [S_DELETE] = { "Apagando", "Deleting", "Siliniyor" },
    [S_JOBDONE] = { "Concluído", "Finished", "Tamamlandı" },
    [S_JOBFAIL] = { "Falhou", "Failed", "Başarısız" },
    [S_JOBCANCEL] = { "Cancelado", "Cancelled", "İptal edildi" },
    [S_INSTALLING] = { "Instalando", "Installing", "Kuruluyor" },
    [S_INSTALLED] = { "Instalado", "Installed", "Kuruldu" },
    [S_INST_QUEUE] = { "mais %d na fila", "%d more waiting", "sırada %d tane daha" },
    [S_PW_WAIT] = { "Precisa de senha", "Needs its password", "Şifre gerekiyor" },
    [S_PW_HOW] = { "Extraia em Arquivos com a senha: o resto instala sozinho", "Extract it in Files with its password: the rest installs by itself", "Dosyalar'da şifresiyle çıkarın: gerisi kendiliğinden kurulur" },
    [S_PW_MORE] = { "mais %d esperando senha", "%d more waiting for a password", "şifre bekleyen %d tane daha" },
    [S_ADDR] = { "Endereço", "Address", "Adres" },
    [S_PORT] = { "Porta", "Port", "Port" },
    [S_STATUS] = { "Estado", "Status", "Durum" },
    [S_MORE] = { "e mais %d", "and %d more", "ve %d tane daha" },
    [S_PIN] = { "Código da página", "Page code", "Sayfa kodu" },
    [S_DISK] = { "Disco", "Disk", "Disk" },
    [S_FREE] = { "livres", "free", "boş" },
    [S_USED] = { "usado", "used", "kullanılan" },
    [S_TB_PREP] = { "Preparando", "Preparing", "Hazırlanıyor" }, /* the TorBox stage, without the name (Kelvin, 0.16.39) */
    [S_TB_ADD] = { "Preparando…", "Preparing…", "Hazırlanıyor…" },
    /* the update card (0.16.50) */
    [S_U_NEW] = { "Versão %s disponível", "Version %s is out", "Sürüm %s mevcut" },
    [S_U_HAVE] = { "Você tem a %s. Seus downloads e configurações continuam.", "You have %s. Your downloads and settings stay.", "Mevcut sürüm: %s. İndirmeleriniz ve ayarlarınız korunur." },
    [S_U_DL] = { "Baixando a versão %s", "Downloading version %s", "Sürüm %s indiriliyor" },
    [S_U_PREP] = { "Preparando a versão %s…", "Preparing version %s…", "Sürüm %s hazırlanıyor…" },
    [S_U_PREP2] = { "Conferindo o arquivo. Leva alguns segundos.", "Checking the file. It takes a few seconds.", "Dosya kontrol ediliyor. Birkaç saniye sürer." },
    [S_U_READY] = { "Versão %s baixada", "Version %s downloaded", "Sürüm %s indirildi" },
    [S_U_READY2] = { "Conferida. Ao instalar, o app fecha e volta atualizado.", "Checked. To install, the app closes and comes back updated.", "Doğrulandı. Kurulurken uygulama kapanır ve güncel açılır." },
    [S_U_INST] = { "Instalando a versão %s…", "Installing version %s…", "Sürüm %s kuruluyor…" },
    [S_U_INST2] = { "Espere o aviso \"PS4DM atualizado\" e abra o app de novo.", "Wait for \"PS4DM updated\" and open the app again.", "\"PS4DM güncellendi\" bildirimini bekleyip yeniden açın." },
    [S_U_ERR] = { "Atualização: %s", "Update: %s", "Güncelleme: %s" },
    [S_U_GET] = { "Baixar a atualização", "Download the update", "Güncellemeyi indir" },
    [S_U_LATER] = { "Depois", "Later", "Sonra" },
    [S_U_FALLBACK] = { "Se falhar, instale pelo GoldHEN → Debug Settings → Package Installer.", "If it fails, install it with GoldHEN → Debug Settings → Package Installer.", "Başarısız olursa GoldHEN → Debug Settings → Package Installer ile kurun." },
    [S_U_SCROLL] = { "↑ ↓ ou analógico direito: rolar", "↑ ↓ or right stick: scroll", "↑ ↓ veya sağ çubuk: kaydır" },
    [S_U_INSTALL] = { "Instalar agora", "Install now", "Şimdi kur" },
    [S_U_RETRY] = { "Tentar de novo", "Try again", "Tekrar dene" },
    [S_U_NOPAD] = { "Para atualizar, abra a página no celular ou no PC.", "To update, open the page on your phone or PC.", "Güncellemek için sayfayı telefon veya PC'de açın." },
    [S_AP_HINT] = { "Apoiar o app", "", "" },
    [S_AP_T] = { "Apoiar o projeto", "", "" },
    [S_AP_TEXT] = { "O PS4DM é gratuito, com tudo liberado. Se ele te ajudou, ajude a pagar as ferramentas que mantêm o app.", "", "" },
    [S_AP_1] = { "Abra o app do seu banco", "", "" },
    [S_AP_2] = { "Em Pix, leia o QR code", "", "" },
    [S_AP_3] = { "Escolha o valor", "", "" },
    [S_AP_CLOSE] = { "Fechar", "", "" },
    [S_U_WAIT] = { "Pode continuar usando o app enquanto baixa.", "You can keep using the app while it downloads.", "İndirme sürerken uygulamayı kullanmaya devam edebilirsiniz." },
};
#define TX(s, id) ((s)->lang == 1 ? T[id].pt : (s)->lang == 2 ? T[id].tr : T[id].en)

/* ---- pieces */
__attribute__((unused)) static void draw_icon(cv_t *c, int x, int y, int sz)
{
    rrect_g(c, x, y, sz, sz, sz / 4, C_ACC, C_ACC2, 0);
    int cx = x + sz / 2, s = sz / 100.0f > 0 ? sz : 80;
    int stem_w = s / 8, top = y + s * 18 / 100, mid = y + s * 52 / 100;
    rect(c, cx - stem_w / 2, top, stem_w, mid - top, 0xffffff);
    for (int j = 0; j < s * 22 / 100; j++) { /* arrow head */
        int half = s * 22 / 100 - j;
        for (int i = -half; i <= half; i++) blend(c, cx + i, mid + j - s * 2 / 100, 0xffffff, 255);
    }
    rrect(c, x + s * 22 / 100, y + s * 76 / 100, s * 56 / 100, s * 7 / 100, s * 3 / 100, 0xffffff);
}

/* a beam of light: its colours run a -> b, it glows around, and its tip is lit */
static void bar(cv_t *c, int x, int y, int w, int h, double frac, uint32_t a, uint32_t b)
{
    const int G = 10;
    float r = h / 2.0f;
    int fw = (int)(w * (frac < 0 ? 0 : frac > 1 ? 1 : frac));
    rrect(c, x, y, w, h, h / 2, C_TRACK);
    if (fw <= 0) return;
    if (fw < h) fw = h;
    for (int i = -G; i < fw + G; i++) {
        uint32_t col = mix(a, b, i < 0 ? 0 : i >= fw ? 255 : i * 255 / fw) & 0xffffff;
        float px = i + 0.5f, dx = px < r ? r - px : px > fw - r ? px - (fw - r) : 0;
        for (int j = -G; j < h + G; j++) {
            float dy = j + 0.5f - r, d = (dx > 0 ? fsqrt(dx * dx + dy * dy) : dy < 0 ? -dy : dy) - r;
            if (d > G) continue;
            if (d > 0.5f) {
                float g = 1 - d / G;
                blend(c, x + i, y + j, col, (int)(g * g * 110));
            } else {
                float cov = d < -0.5f ? 1 : 0.5f - d;
                int hl = j < h / 2 ? 110 - j * 200 / h : 0;
                blend(c, x + i, y + j, hl > 0 ? mix(col, 0xffffff, hl) & 0xffffff : col, (int)(cov * 255));
            }
        }
    }
    if (frac < 1) /* the tip */
        for (int j = -16; j <= 16; j++)
            for (int i = -16; i <= 16; i++) {
                float d = fsqrt((float)(i * i + j * j));
                if (d >= 16) continue;
                float g = 1 - d / 16;
                blend(c, x + fw - h / 2 + i, y + h / 2 + j, d < 6 ? 0xffffff : b, d < 6 ? 255 : (int)(g * g * 330 > 255 ? 255 : g * g * 330));
            }
}

#if UI_THEME != 7 && UI_THEME != 6 && UI_THEME != 4 && UI_THEME != 3 && UI_THEME /* they draw their own */
__attribute__((unused)) static void draw_qr(cv_t *c, int x, int y, int size, const char *url)
{
    uint8_t m[QR_MAX * QR_MAX];
    int n = qr_make(url, m);
    rrect(c, x, y, size, size, 16, 0xffffff);
    if (!n) return;
    int quiet = 3, unit = size / (n + 2 * quiet), used = unit * n, off = (size - used) / 2;
    for (int j = 0; j < n; j++)
        for (int i = 0; i < n; i++)
            if (m[j * n + i]) rect(c, x + off + i * unit, y + off + j * unit, unit, unit, 0x0b1222);
}
#endif

/* A controller button and what it does: a round chip with X or O, then the words. Returns the width drawn. */
static int pad_hint(cv_t *c, int x, int y, int cross, const char *label)
{
    const int d = 56;
    rrect(c, x, y, d, d, d / 2, cross ? 0x5a8dff : 0xff6b8a);
    rrect(c, x + 3, y + 3, d - 6, d - 6, (d - 6) / 2, C_CARD);
    text(c, x + (d - FONT_W) / 2, y + (d - FONT_H) / 2, cross ? "X" : "O", 1, cross ? 0x5a8dff : 0xff6b8a, 0);
    return d + 16 + text(c, x + d + 16, y + (d - FONT_H) / 2, label, 1, C_TEXT, 0);
}

/* The update card over everything (0.16.50): the screen behind is dimmed, the card says what is going on and which
 * buttons do what. */
/* ---- the release text on the update card (0.16.52): the same markdown the page shows, as plain lines. Headings,
 * bullets and quotes are kept; links, bold and code lose their marks; tables (the file list) are left out, as on the
 * page; what the font cannot draw (emoji) is dropped. */
#define NOTE_COLS 84 /* (card width - margins - scroll bar) / 16 px */
#define NOTE_MAX 160
typedef struct {
    char t[NOTE_COLS * 4 + 8];
    unsigned char kind, indent; /* kind: 0 text, 1 heading, 2 quote, 3 blank */
} note_line_t;
#if UI_THEME
extern note_line_t ui_notes[NOTE_MAX];
#else
note_line_t ui_notes[NOTE_MAX];
#endif
#define g_notes ui_notes

static int font_has(unsigned cp)
{
    if (cp >= 32 && cp < 127) return 1;
    for (int i = 95; i < FONT_N; i++)
        if (font_cp[i] == cp) return 1;
    return 0;
}

static void put_cp(char *o, size_t *k, size_t n, unsigned cp)
{
    char b[4];
    int m = cp < 0x80 ? 1 : cp < 0x800 ? 2 : 3;
    if (m == 1) b[0] = (char)cp;
    else if (m == 2) { b[0] = (char)(0xc0 | cp >> 6); b[1] = (char)(0x80 | (cp & 63)); }
    else { b[0] = (char)(0xe0 | cp >> 12); b[1] = (char)(0x80 | (cp >> 6 & 63)); b[2] = (char)(0x80 | (cp & 63)); }
    if (*k + m + 1 > n) return;
    memcpy(o + *k, b, m);
    *k += m;
}

/* One markdown item into plain text: [text](link) -> text, ** and ` gone, the controller symbols the font has */
static void md_plain(const char *in, char *o, size_t n)
{
    size_t k = 0;
    const char *p = in;
    while (*p) {
        if (p[0] == '*' && p[1] == '*') { p += 2; continue; }
        if (*p == '`') { p++; continue; }
        if (*p == ']' && p[1] == '(') { /* drop the link's address */
            const char *e = strchr(p, ')');
            if (e) { p = e + 1; continue; }
        }
        if (*p == '[') { p++; continue; }
        unsigned cp = next_cp(&p);
        if (cp == 0x2705) cp = 0x2713;             /* ✅ -> ✓ */
        else if (cp == 0x2715 || cp == 0x2716) cp = 'X'; /* ✕ */
        else if (cp == 0x25EF || cp == 0x25CB) cp = 'O'; /* ◯ */
        if (!font_has(cp)) continue;
        if (cp == ' ' && (k == 0 || o[k - 1] == ' ')) continue;
        put_cp(o, &k, n, cp);
    }
    while (k && o[k - 1] == ' ') k--;
    o[k] = 0;
}

static int add_line(int nl, const char *t, int kind, int indent)
{
    if (nl >= NOTE_MAX) return nl;
    snprintf(g_notes[nl].t, sizeof(g_notes[nl].t), "%s", t);
    g_notes[nl].kind = (unsigned char)kind;
    g_notes[nl].indent = (unsigned char)indent;
    return nl + 1;
}

/* Wraps one item at word ends into lines of cols characters; a bullet's next lines hang under its text */
static int wrap_item(int nl, const char *t, int kind, int indent, int cols)
{
    const char *p = t;
    int hang = !strncmp(t, "\xe2\x80\xa2 ", 4) ? 2 : 0, first = 1;
    while (*p && nl < NOTE_MAX) {
        int ind = indent + (first ? 0 : hang), w = cols - ind;
        const char *q = p, *cut = NULL;
        int n = 0;
        while (*q && n < w) {
            if (*q == ' ') cut = q;
            next_cp(&q);
            n++;
        }
        if (!*q || !cut) cut = q;
        char b[sizeof(g_notes[0].t)];
        size_t len = (size_t)(cut - p) < sizeof(b) - 1 ? (size_t)(cut - p) : sizeof(b) - 1;
        memcpy(b, p, len);
        b[len] = 0;
        nl = add_line(nl, b, kind, ind);
        p = cut;
        while (*p == ' ') p++;
        first = 0;
    }
    return nl;
}

static int notes_layout(const char *md)
{
    int nl = 0;
    char item[1600] = "", plain[1600];
    int ikind = -1, iind = 0, skipsec = 0;
    int started = strstr(md, "\n## ") == NULL && strncmp(md, "## ", 3) != 0; /* no sections: all of it */
    const char *p = md;
#define FLUSH() do { if (ikind >= 0) { md_plain(item, plain, sizeof(plain)); if (plain[0]) nl = wrap_item(nl, plain, ikind, iind, NOTE_COLS); } ikind = -1; item[0] = 0; } while (0)
    while (*p && nl < NOTE_MAX) {
        const char *e = strchr(p, '\n');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        char raw[700];
        if (len >= sizeof(raw)) len = sizeof(raw) - 1;
        memcpy(raw, p, len);
        raw[len] = 0;
        if (len && raw[len - 1] == '\r') raw[--len] = 0;
        p = e ? e + 1 : p + strlen(p);
        char *l = raw;
        int quote = 0;
        if (*l == '>') { quote = 1; l++; if (*l == ' ') l++; }
        /* 0.16.52 (Kelvin): only what is new -- from the first "##" on, without "Como atualizar" and "Arquivos" */
        {
            const char *h = l;
            while (*h == ' ') h++;
            if (h[0] == '#' && h[1] == '#' && h[2] == ' ') {
                const char *n = h + 3;
                while (*n && !((*n >= 'A' && *n <= 'Z') || (*n >= 'a' && *n <= 'z'))) n++;
                started = 1;
                skipsec = !strncasecmp(n, "como atualizar", 14) || !strncasecmp(n, "how to update", 13) ||
                          !strncasecmp(n, "arquivos", 8) || !strncasecmp(n, "files", 5);
            }
            if (!started || skipsec) continue;
        }
        int lead = 0;
        while (l[lead] == ' ') lead++;
        char *t = l + lead;
        if (!*t || *t == '|') { /* a blank line ends the item; one blank line between blocks */
            FLUSH();
            if (nl > 0 && g_notes[nl - 1].kind != 3 && g_notes[nl - 1].kind != 1) nl = add_line(nl, "", 3, 0);
            continue;
        }
        if (*t == '#') {
            int h = 0;
            while (t[h] == '#') h++;
            FLUSH();
            if (h == 1) continue; /* the title: the card already says which version */
            if (nl > 0 && g_notes[nl - 1].kind != 3) nl = add_line(nl, "", 3, 0);
            md_plain(t + h + (t[h] == ' '), plain, sizeof(plain));
            nl = wrap_item(nl, plain, 1, 0, NOTE_COLS);
            continue;
        }
        int bullet = (t[0] == '-' || t[0] == '*') && t[1] == ' ';
        int num = 0;
        while (t[num] >= '0' && t[num] <= '9') num++;
        int numbered = num > 0 && t[num] == '.' && t[num + 1] == ' ';
        if (bullet || numbered) {
            FLUSH();
            ikind = quote ? 2 : 0;
            iind = lead / 2 * 2;
            if (bullet) snprintf(item, sizeof(item), "• %s", t + 2);
            else snprintf(item, sizeof(item), "%s", t);
            continue;
        }
        if (ikind >= 0 && (lead >= 2 || ikind == (quote ? 2 : 0))) { /* the item goes on */
            size_t k = strlen(item);
            snprintf(item + k, sizeof(item) - k, " %s", t);
            continue;
        }
        FLUSH();
        ikind = quote ? 2 : 0;
        iind = 0;
        snprintf(item, sizeof(item), "%s", t);
    }
    FLUSH();
#undef FLUSH
    while (nl > 0 && (g_notes[nl - 1].kind == 3 || g_notes[nl - 1].kind == 1)) nl--; /* "Arquivos": its table is left out */
    while (nl > 0 && g_notes[0].kind == 3) { memmove(g_notes, g_notes + 1, sizeof(g_notes[0]) * (size_t)(nl - 1)); nl--; }
    return nl;
}

#if UI_THEME
__attribute__((unused)) static int notes_lines_(const char *md)
#else
int ui_notes_lines(const char *md)
#endif
{
    return md && md[0] ? notes_layout(md) : 0;
}

/* part 0: the dimmed screen, the card, its title and buttons (the same while only the scroll changes, so it is kept);
 * part 1: the release text and its scroll bar, over part 0 */
static void draw_update(cv_t *c, const ui_state_t *s, int part)
{
    char buf[200];
    const int W = 1560, H = 940, X = (UI_W - W) / 2, Y = (UI_H - H) / 2;
    int ny = Y + 186 + (s->upd == 2 ? 56 : 0);
    const int LH = 40, rows = UI_NOTES_ROWS - (s->upd == 2 ? 1 : 0);
    int nl = s->upd_notes[0] ? notes_layout(s->upd_notes) : 0;
    if (part == 1) {
        if (nl <= 0) return;
        int top = s->upd_scroll, maxtop = nl > rows ? nl - rows : 0;
        if (top > maxtop) top = maxtop;
        if (top < 0) top = 0;
        int y = ny + 18;
        for (int i = top; i < nl && i < top + rows; i++, y += LH) {
            const note_line_t *L = &g_notes[i];
            if (L->kind == 3) continue;
            int x = X + 74 + L->indent * FONT_W;
            uint32_t col = L->kind == 1 ? C_ACC : L->kind == 2 ? C_DIM : C_TEXT;
            text(c, x, y, L->t, 1, col, X + W - 100 - x);
        }
        if (maxtop > 0) { /* a scroll bar, so it shows there is more */
            int th = rows * LH, bh = th * rows / nl;
            if (bh < 40) bh = 40;
            int by = ny + 18 + (th - bh) * top / maxtop;
            rrect(c, X + W - 66, ny + 18, 8, th, 4, C_EDGE);
            rrect(c, X + W - 66, by, 8, bh, 4, C_ACC);
        }
        return;
    }
    /* the screen behind at about 3/8 of its brightness, with shifts and masks: mix() on every pixel took ~300 ms per
     * picture on the console (log, 17/12), and the TV thread must stay light */
    for (int y = 0; y < UI_H; y++) {
        uint32_t *row = c->px + (long)y * c->pitch;
        for (int x = 0; x < UI_W; x++) {
            uint32_t p = row[x];
            row[x] = ((p >> 2) & 0x3f3f3f) + ((p >> 3) & 0x1f1f1f);
        }
    }
    /* 0.16.52: the page's card on the TV -- the title, the release text (the d-pad scrolls it) and the buttons */
    rrect(c, X - 3, Y - 3, W + 6, H + 6, 26, C_ACC);
    rrect(c, X, Y, W, H, 24, C_CARD);
    rrect_g(c, X + 40, Y + 40, 10, 64, 5, C_ACC, C_ACC2, 0);
    int title, line2;
    uint32_t line2col = C_DIM;
    switch (s->upd) {
    case 1: title = S_U_NEW; line2 = S_U_HAVE; break;
    case 2: title = S_U_DL; line2 = S_U_WAIT; break;
    case 3: title = S_U_READY; line2 = S_U_READY2; break;
    case 4: title = S_U_INST; line2 = S_U_INST2; break;
    case 6: title = S_U_PREP; line2 = S_U_PREP2; break;
    default: title = S_U_NEW; line2 = S_U_ERR; line2col = C_RED; break;
    }
    snprintf(buf, sizeof(buf), TX(s, title), s->upd_ver);
    text(c, X + 74, Y + 36, buf, 2, C_TEXT, W - 114);
    if (line2 == S_U_HAVE) snprintf(buf, sizeof(buf), TX(s, S_U_HAVE), s->version);
    else if (line2 == S_U_ERR) snprintf(buf, sizeof(buf), TX(s, S_U_ERR), s->upd_err);
    else snprintf(buf, sizeof(buf), "%s", TX(s, line2));
    text(c, X + 74, Y + 122, buf, 1, line2col, W - 148);
    if (s->upd == 2) {
        ny = Y + 186;
        double f = s->upd_pct >= 0 ? s->upd_pct / 100.0 : 0;
        bar(c, X + 74, ny + 6, W - 148 - 110, 20, f, C_ACC, C_ACC2);
        if (s->upd_pct >= 0) {
            snprintf(buf, sizeof(buf), "%d%%", s->upd_pct);
            text_right(c, X + W - 74, ny, buf, 1, C_DIM);
        }
        ny += 56;
    }
    if (nl > 0) { /* the box the text goes in (part 1 writes it) */
        rect(c, X + 74, ny, W - 148, 2, C_EDGE);
        rect(c, X + 74, ny + 18 + rows * LH + 6, W - 148, 2, C_EDGE);
    }
    text(c, X + 74, Y + H - 160, TX(s, S_U_FALLBACK), 1, C_DIM, W - 148);
    int by = Y + H - 100, bx = X + 74;
    if (s->upd == 1 || s->upd == 3 || s->upd == 5) {
        if (!s->upd_pad) {
            text(c, bx, by + 12, TX(s, S_U_NOPAD), 1, C_AMBER, W - 148);
        } else {
            const char *yes = s->upd == 1 ? TX(s, S_U_GET) : s->upd == 5 ? TX(s, S_U_RETRY) : TX(s, S_U_INSTALL);
            const char *no = TX(s, S_U_LATER);
            bx += pad_hint(c, bx, by, 1, yes) + 64;
            pad_hint(c, bx, by, 0, no);
            if (nl > rows) text_right(c, X + W - 74, by + 12, TX(s, S_U_SCROLL), 1, C_DIM);
        }
    }
}

static void draw_main(uint32_t *px, int pitch, const ui_state_t *s);

/* 0.16.52: with the update card up, everything but its text is drawn once and kept, so a scroll (d-pad or stick)
 * only copies it back and writes the text: the whole picture took ~320 ms on the console, too slow to scroll. */
static void draw_support(cv_t *c, const ui_state_t *s);
static uint32_t *g_card_cache;
static ui_state_t g_card_key;

void ui_draw(uint32_t *px, int pitch, const ui_state_t *s)
{
#if !UI_THEME
    static int was;
    if (s->theme != was) { /* the card's kept picture is of the look before */
        was = s->theme;
        free(g_card_cache);
        g_card_cache = NULL;
    }
    if (s->theme == 1) { ui_draw_anime(px, pitch, s); return; }
    if (s->theme == 2) { ui_draw_ouro(px, pitch, s); return; }
    if (s->theme == 3) { ui_draw_azul(px, pitch, s); return; }
    if (s->theme == 4) { ui_draw_aurora(px, pitch, s); return; }
    if (s->theme == 5) { ui_draw_rubi(px, pitch, s); return; }
    if (s->theme == 6) { ui_draw_painel(px, pitch, s); return; }
    if (s->theme == 7) { ui_draw_ondas(px, pitch, s); return; }
#endif
    cv_t cv = { px, pitch };
    if (!s->upd) {
        free(g_card_cache);
        g_card_cache = NULL;
        draw_main(px, pitch, s);
        if (s->apoio == 2) draw_support(&cv, s);
        return;
    }
    ui_state_t *k = &g_card_key;
    static ui_state_t now;
    now = *s;
    now.upd_scroll = 0;
    memset(now.hist, 0, sizeof(now.hist)); /* moves every second, and is under the card */
    size_t bytes = (size_t)UI_W * UI_H * 4;
    if (g_card_cache && pitch == UI_W && !memcmp(&now, k, sizeof(now))) {
        memcpy(px, g_card_cache, bytes);
    } else {
        draw_main(px, pitch, s);
        draw_update(&cv, s, 0);
        if (pitch == UI_W) {
            if (!g_card_cache) g_card_cache = malloc(bytes);
            if (g_card_cache) {
                memcpy(g_card_cache, px, bytes);
                *k = now;
            }
        }
    }
    draw_update(&cv, s, 1);
}

#include "ui_apoio.h"

#if UI_THEME == 0
#include "ui_classico.h"
#elif UI_THEME == 1
#include "ui_anime.h"
#elif UI_THEME == 2
#include "ui_ouro.h"
#elif UI_THEME == 3
#include "ui_azul.h"
#elif UI_THEME == 4
#include "ui_aurora.h"
#elif UI_THEME == 5
#include "ui_rubi.h"
#elif UI_THEME == 6
#include "ui_painel.h"
#else
#include "ui_ondas.h"
#endif

#if !UI_THEME
int ui_anim_aurora(ui_anim_t *a, const ui_anim_t *old);
int ui_anim_ouro(ui_anim_t *a, const ui_anim_t *old);
int ui_anim_rubi(ui_anim_t *a, const ui_anim_t *old);
void ui_anim_draw_aurora(const ui_anim_t *a, const uint32_t *pic, uint32_t *dst, ui_anim_was_t *was, long long ms);
void ui_anim_draw_ouro(const ui_anim_t *a, const uint32_t *pic, uint32_t *dst, ui_anim_was_t *was, long long ms);
void ui_anim_draw_rubi(const ui_anim_t *a, const uint32_t *pic, uint32_t *dst, ui_anim_was_t *was, long long ms);
void ui_anim_draw(const ui_anim_t *a, const uint32_t *pic, uint32_t *dst, ui_anim_was_t *was, long long ms)
{
    (a->path >= 2000 ? ui_anim_draw_ouro : a->path >= 1000 ? ui_anim_draw_rubi : ui_anim_draw_aurora)(a, pic, dst, was, ms);
}
int ui_anim(const ui_state_t *s, ui_anim_t *a, const ui_anim_t *old)
{
    a->path = 0;
    if (s->upd || s->apoio == 2) return 0;
    return s->theme == 4 ? ui_anim_aurora(a, old) : s->theme == 2 ? ui_anim_ouro(a, old) : s->theme == 5 ? ui_anim_rubi(a, old) : 0;
}
#endif

static void draw_main(uint32_t *px, int pitch, const ui_state_t *s) { draw_main_new(px, pitch, s); }
