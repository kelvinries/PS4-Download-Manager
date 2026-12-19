const $ = function (id) { return document.getElementById(id); };
const T = PT ? {
  conf: "Configuração", intro: "Ligue o Modo PS4 no ícone da extensão. Depois, quando você clicar em baixar num site (depois dos anúncios e do captcha), o download é cancelado aqui e enviado ao PS4. Também há \"Enviar link para o PS4\" no botão direito de um link.",
  addr: "Endereço do PS4", code: "Código da TV", hcode: "Os 4 dígitos que aparecem na tela do PS4. Deixe vazio se a proteção da página estiver desligada.",
  dir: "Pasta no PS4", hdir: "Por exemplo /data/Homebrew", conns: "Conexões", hconns: "0 usa o do app (1 a 32).",
  save: "Salvar e testar", saved: "Salvo. PS4 conectado.", bad: "Salvo, mas sem conexão com o PS4: ",
} : {
  conf: "Settings", intro: "Turn PS4 mode on from the extension icon. Then, when you press download on a site (after the ads and the captcha), the download is cancelled here and sent to the PS4. There is also \"Send link to the PS4\" in the right-click menu of a link.",
  addr: "PS4 address", code: "TV code", hcode: "The 4 digits on the PS4's screen. Leave empty when the page protection is off.",
  dir: "Folder on the PS4", hdir: "For example /data/Homebrew", conns: "Connections", hconns: "0 uses the app's (1 to 32).",
  save: "Save and test", saved: "Saved. PS4 connected.", bad: "Saved, but no connection to the PS4: ",
};
$("t-conf").textContent = T.conf; $("intro").textContent = T.intro; $("ver").textContent = "v" + chrome.runtime.getManifest().version; $("l-addr").textContent = T.addr; $("l-code").textContent = T.code; $("h-code").textContent = T.hcode;
$("l-dir").textContent = T.dir; $("h-dir").textContent = T.hdir; $("l-conns").textContent = T.conns; $("h-conns").textContent = T.hconns; $("save").textContent = T.save;
getCfg().then(function (c) { $("addr").value = c.addr; $("code").value = c.code; $("dir").value = c.dir; $("conns").value = c.conns; });
$("save").onclick = async function () {
  const cfg = { addr: $("addr").value.trim(), code: $("code").value.trim(), dir: $("dir").value.trim() || DEFAULTS.dir, conns: Math.min(32, Math.max(0, parseInt($("conns").value, 10) || 0)) };
  await chrome.storage.local.set(cfg);
  const m = $("msg"); m.className = "status"; m.textContent = PT ? "Testando…" : "Testing…";
  try { await ps4Fetch(Object.assign({}, DEFAULTS, cfg), "/api/state"); m.className = "status ok"; m.textContent = T.saved; }
  catch (e) { m.className = "status bad"; m.textContent = T.bad + e.message; }
};
