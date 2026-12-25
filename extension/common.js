/* Shared by the background script, the popup and the options page */
const DEFAULTS = { addr: "http://192.168.1.80:8130", code: "", dir: "/data/Homebrew", conns: 0, mode: "off",
  /* 1.2.0: what the PS4 does when the download ends, as the page's "When done: extract and install" */
  after: false, after_del: false, after_pw: "" };
const _navLang = String(navigator.language || "").toLowerCase();
const LANG = _navLang.startsWith("pt") ? "pt" : _navLang.startsWith("tr") ? "tr" : "en";
const PT = LANG === "pt";
const TR = LANG === "tr";
function tr(pt, en, trText) { return LANG === "pt" ? pt : LANG === "tr" ? trText : en; }
const TXT = {
  sent: tr("Enviado ao PS4", "Sent to the PS4", "PS4'e gönderildi"),
  failed: tr("Não foi possível enviar ao PS4", "Could not send it to the PS4", "PS4'e gönderilemedi"),
  /* 1.1.0: a download that could not go to the PS4 waits, paused, instead of filling the PC */
  paused: tr(
    "O download ficou pausado no PC. Abra o app no PS4 e tente de novo, ou retome no navegador para baixar aqui.",
    "The download is paused on the PC. Open the app on the PS4 and try again, or resume it in the browser to download here.",
    "İndirme bilgisayarda duraklatıldı. PS4'teki uygulamayı açıp tekrar deneyin veya buraya indirmek için tarayıcıda devam ettirin."
  ),
  cancelled: tr(
    "O download foi cancelado no PC. Abra o app no PS4 e tente de novo.",
    "The download was cancelled on the PC. Open the app on the PS4 and try again.",
    "İndirme bilgisayarda iptal edildi. PS4'teki uygulamayı açıp tekrar deneyin."
  ),
  /* 1.1.1 */
  offline: tr(
    "O PS4 não respondeu (o app PS4DM está aberto no PS4?).",
    "The PS4 did not answer (is the PS4DM app open on the PS4?).",
    "PS4 yanıt vermedi (PS4DM uygulaması PS4'te açık mı?)."
  ),
  menu: tr("Enviar link para o PS4", "Send link to the PS4", "Bağlantıyı PS4'e gönder"),
  on: tr("Modo PS4 ligado: os downloads vão para o PS4", "PS4 mode on: downloads go to the PS4", "PS4 modu açık: indirmeler PS4'e gönderilir"),
  off: tr("Modo PS4 desligado: os downloads ficam neste computador", "PS4 mode off: downloads stay on this computer", "PS4 modu kapalı: indirmeler bu bilgisayarda kalır"),
};

async function getCfg() {
  const c = await chrome.storage.local.get(Object.keys(DEFAULTS));
  return Object.assign({}, DEFAULTS, c);
}

function baseUrl(addr) {
  let a = String(addr || "").trim().replace(/\/+$/, "");
  if (!/^https?:\/\//i.test(a)) a = "http://" + a;
  return a;
}

/* The PS4 asks for its TV code as the password of an HTTP login with an empty user name */
function authHeaders(cfg) {
  const h = { "Content-Type": "application/json" };
  if (cfg.code) h["Authorization"] = "Basic " + btoa(":" + cfg.code);
  return h;
}

async function ps4Fetch(cfg, path, body) {
  /* 1.1.1: a PS4 that is off or has the app closed gets 5 s, not the browser's long wait */
  const ctl = new AbortController();
  const timer = setTimeout(function () { ctl.abort(); }, 5000);
  let r;
  try {
    r = await fetch(baseUrl(cfg.addr) + path, {
      method: body ? "POST" : "GET",
      headers: authHeaders(cfg),
      body: body ? JSON.stringify(body) : undefined,
      signal: ctl.signal,
    });
  } catch (e) {
    throw new Error(TXT.offline);
  } finally { clearTimeout(timer); }
  let j = null;
  try { j = await r.json(); } catch (e) { /* not JSON */ }
  if (r.status === 401) throw new Error(tr("código da TV errado ou faltando", "wrong or missing TV code", "TV kodu yanlış veya eksik"));
  if (!r.ok || (j && j.ok === false)) throw new Error((j && j.error) || "HTTP " + r.status);
  return j;
}

async function cookieHeader(url) {
  try {
    const list = await chrome.cookies.getAll({ url });
    return list.map(function (c) { return c.name + "=" + c.value; }).join("; ");
  } catch (e) { return ""; }
}

/* Sends link to the PS4 as a download, with what the site would see from this browser */
async function sendToPs4(url, referer) {
  const cfg = await getCfg();
  const body = { url, dir: cfg.dir || DEFAULTS.dir, agent: navigator.userAgent };
  if (cfg.conns > 0) body.connections = cfg.conns;
  if (cfg.after) { body.after = true; body.after_del = !!cfg.after_del; if (cfg.after_pw) body.after_pw = cfg.after_pw; }
  if (referer) body.referer = referer;
  const ck = await cookieHeader(url);
  if (ck && ck.length < 4000 && !/[\r\n]/.test(ck)) body.cookie = ck;
  return ps4Fetch(cfg, "/api/downloads", body);
}
