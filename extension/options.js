const $ = function (id) { return document.getElementById(id); };
document.documentElement.lang = LANG === "pt" ? "pt-BR" : LANG === "tr" ? "tr" : "en";
const T = PT ? {
  conf: "Configuração", intro: "Ligue o Modo PS4 no ícone da extensão. Depois, quando você clicar em baixar num site (depois dos anúncios e do captcha), o download é cancelado aqui e enviado ao PS4. Também há \"Enviar link para o PS4\" no botão direito de um link.",
  addr: "Endereço do PS4", code: "Código da TV", hcode: "Os 4 dígitos que aparecem na TV.",
  dir: "Pasta no PS4", hdir: "Por exemplo /data", conns: "Conexões", hconns: "0 usa o do app (1 a 32).",
  tafter: "Quando o download terminar", after: "Extrair e instalar no PS4", afterdel: "Apagar o compactado depois de extrair",
  afterpw: "Senha dos compactados (se tiver)", hafterpw: "Usada em todos os downloads enviados. Se um arquivo tiver outra senha, digite-a na aba Arquivos do app ao extrair.",
  pick: "📁 Escolher pasta", use: "Usar esta pasta", close: "Fechar", drives: "Discos do PS4", internal: "HD interno", free: "livres",
  nofolders: "Nenhuma pasta aqui. Você pode usar esta mesma.", loading: "Carregando…",
  save: "Salvar e testar", saved: "Salvo. PS4 conectado.", bad: "Salvo, mas sem conexão com o PS4: ",
} : TR ? {
  conf: "Ayarlar", intro: "Eklenti simgesinden PS4 modunu açın. Ardından bir sitede indirmeye tıkladığınızda (reklam ve captcha sonrası), indirme burada iptal edilip PS4'e gönderilir. Ayrıca bir bağlantıya sağ tıklayarak \"Bağlantıyı PS4'e gönder\" seçeneğini kullanabilirsiniz.",
  addr: "PS4 adresi", code: "TV kodu", hcode: "TV'de görünen 4 hane.",
  dir: "PS4'teki klasör", hdir: "Örneğin /data", conns: "Bağlantı sayısı", hconns: "0 uygulamanın ayarını kullanır (1 ila 32).",
  tafter: "İndirme tamamlandığında", after: "PS4'te çıkar ve kur", afterdel: "Çıkardıktan sonra arşivi sil",
  afterpw: "Arşiv şifresi (varsa)", hafterpw: "Gönderilen tüm indirmelerde kullanılır. Bir dosyanın farklı şifresi varsa çıkarırken uygulamanın Dosyalar sekmesinde girin.",
  pick: "📁 Klasör seç", use: "Bu klasörü kullan", close: "Kapat", drives: "PS4 diskleri", internal: "Dahili disk", free: "boş",
  nofolders: "Burada klasör yok. Bu klasörü kullanabilirsiniz.", loading: "Yükleniyor…",
  save: "Kaydet ve test et", saved: "Kaydedildi. PS4 bağlandı.", bad: "Kaydedildi, ancak PS4 bağlantısı yok: ",
} : {
  conf: "Settings", intro: "Turn PS4 mode on from the extension icon. Then, when you press download on a site (after the ads and the captcha), the download is cancelled here and sent to the PS4. There is also \"Send link to the PS4\" in the right-click menu of a link.",
  addr: "PS4 address", code: "TV code", hcode: "The 4 digits shown on the TV.",
  dir: "Folder on the PS4", hdir: "For example /data", conns: "Connections", hconns: "0 uses the app's (1 to 32).",
  tafter: "When the download ends", after: "Extract and install on the PS4", afterdel: "Delete the archive after extracting",
  afterpw: "Archive password (if any)", hafterpw: "Used for every download sent. If a file has another password, type it in the app's Files tab when extracting.",
  pick: "📁 Choose folder", use: "Use this folder", close: "Close", drives: "PS4 drives", internal: "Internal drive", free: "free",
  nofolders: "No folders here. You can use this one.", loading: "Loading…",
  save: "Save and test", saved: "Saved. PS4 connected.", bad: "Saved, but no connection to the PS4: ",
};
$("t-conf").textContent = T.conf; $("intro").textContent = T.intro; $("ver").textContent = "v" + chrome.runtime.getManifest().version; $("l-addr").textContent = T.addr; $("l-code").textContent = T.code; $("h-code").textContent = T.hcode;
$("l-dir").textContent = T.dir; $("h-dir").textContent = T.hdir; $("l-conns").textContent = T.conns; $("h-conns").textContent = T.hconns; $("save").textContent = T.save;
$("t-after").textContent = T.tafter; $("l-after").textContent = T.after; $("l-after-del").textContent = T.afterdel; $("l-after-pw").textContent = T.afterpw; $("h-after-pw").textContent = T.hafterpw;
$("after").onchange = function () { $("after-sub").hidden = !this.checked; };
/* 1.3.0: the code's box, only for a PS4 that asks for it */
function showCode(on, focus) { $("code-box").hidden = !on; if (on && focus) $("code").focus(); }
async function asked() { return !!(await chrome.storage.local.get(["askcode"])).askcode; }
asked().then(function (on) { if (on) showCode(true); });
getCfg().then(function (c) { if (c.code) showCode(true); $("addr").value = c.addr; $("code").value = c.code; $("dir").value = c.dir; $("conns").value = c.conns;
  $("after").checked = !!c.after; $("after-del").checked = !!c.after_del; $("after-pw").value = c.after_pw || ""; $("after-sub").hidden = !c.after; });
$("save").onclick = async function () {
  const cfg = { addr: $("addr").value.trim(), code: $("code").value.trim(), dir: $("dir").value.trim() || DEFAULTS.dir, conns: Math.min(32, Math.max(0, parseInt($("conns").value, 10) || 0)),
    after: $("after").checked, after_del: $("after-del").checked, after_pw: $("after-pw").value };
  await chrome.storage.local.set(cfg);
  const m = $("msg"); m.className = "status"; m.textContent = tr("Testando…", "Testing…", "Test ediliyor…");
  const full = Object.assign({}, DEFAULTS, cfg);
  try {
    await ps4Fetch(full, "/api/state", undefined, true);
    /* a code is saved, but does this PS4 want one? If not, it is forgotten and its box goes away */
    let wants = false;
    if (full.code) try { await ps4Fetch(Object.assign({}, full, { code: "" }), "/api/state", undefined, true); } catch (e) { wants = true; }
    if (!wants) { full.code = ""; $("code").value = ""; await chrome.storage.local.set({ code: "", askcode: false }); }
    showCode(wants);
    /* 1.2.1: a folder that is not there is said now, not at the first download */
    try { await ps4Fetch(full, "/api/fs/list?path=" + encodeURIComponent(cfg.dir), undefined, true); }
    catch (e) { if (e.answered) throw answered(noFolder(cfg.dir)); throw e; }
    m.className = "status ok"; m.textContent = T.saved;
  } catch (e) { m.className = "status bad"; m.textContent = e.answered ? e.message : T.bad + e.message;
    if (await asked() && $("code-box").hidden) showCode(true, true); }
};

/* 1.2.0: the folders of the PS4, from the same lists the app's Files tab uses (only folders, nothing can be changed here) */
$("pick").textContent = T.pick; $("pk-use").textContent = T.use; $("pk-close").textContent = T.close;
let pkCur = null, pkRoot = true;
function pkCfg() { return Object.assign({}, DEFAULTS, { addr: $("addr").value.trim(), code: $("code").value.trim() }); }
function gb(n) { return (n / 1073741824).toFixed(1).replace(".", PT || TR ? "," : ".") + " GB"; }
function pkItem(text, note, onclick) {
  const b = document.createElement("button"); b.type = "button"; b.className = "pk-item";
  const t = document.createElement("span"); t.textContent = text; b.appendChild(t);
  if (note) { const n = document.createElement("small"); n.textContent = note; b.appendChild(n); }
  b.onclick = onclick; $("pk-list").appendChild(b);
}
async function pkShow(path) {
  const m = $("pk-msg"); m.className = "status"; m.textContent = T.loading;
  try {
    if (path === null) {
      const r = await ps4Fetch(pkCfg(), "/api/fs/roots", undefined, true);
      $("pk-list").textContent = ""; pkCur = null; pkRoot = true;
      $("pk-path").textContent = T.drives; $("pk-up").disabled = true; $("pk-use").disabled = true;
      (r.roots || []).forEach(function (d) {
        const name = d.path === "/data" ? T.internal + " (/data)" : d.path;
        pkItem(name, d.total ? gb(d.free) + " " + T.free : "", function () { pkShow(d.path); });
      });
    } else {
      const r = await ps4Fetch(pkCfg(), "/api/fs/list?path=" + encodeURIComponent(path), undefined, true);
      $("pk-list").textContent = ""; pkCur = r.path; pkRoot = !!r.root;
      $("pk-path").textContent = r.path; $("pk-up").disabled = false; $("pk-use").disabled = false;
      const dirs = (r.entries || []).filter(function (e) { return e.dir && e.name !== "$RECYCLE.BIN" && e.name !== "System Volume Information"; });
      dirs.sort(function (a, b) { return a.name.localeCompare(b.name); });
      dirs.forEach(function (e) { pkItem("📁 " + e.name, "", function () { pkShow(r.path.replace(/\/+$/, "") + "/" + e.name); }); });
      if (!dirs.length) { const p = document.createElement("div"); p.className = "pk-empty"; p.textContent = T.nofolders; $("pk-list").appendChild(p); }
    }
    m.textContent = "";
  } catch (e) { m.className = "status bad"; m.textContent = e.message; if (await asked()) showCode(true); }
}
$("pick").onclick = function () { $("picker").hidden = false; const d = $("dir").value.trim(); pkShow(d || null).then(function () { if (d && pkCur === null && $("pk-msg").className === "status bad") pkShow(null); }); };
$("pk-up").onclick = function () { if (pkCur === null) return; if (pkRoot) return pkShow(null); pkShow(pkCur.replace(/\/[^\/]+\/?$/, "") || "/"); };
$("pk-use").onclick = function () { if (pkCur) { $("dir").value = pkCur; $("picker").hidden = true; } };
$("pk-close").onclick = function () { $("picker").hidden = true; };

/* the keyboard, as on any computer: Enter saves, Esc closes the folder list */
["addr", "code", "conns", "dir", "after-pw"].forEach(function (id) {
  $(id).addEventListener("keydown", function (e) { if (e.key === "Enter" && !e.isComposing) { e.preventDefault(); $("save").click(); } });
});
document.addEventListener("keydown", function (e) { if (e.key === "Escape" && !$("picker").hidden) { e.preventDefault(); $("picker").hidden = true; } });
