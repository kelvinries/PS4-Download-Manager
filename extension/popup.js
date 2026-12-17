const $ = function (id) { return document.getElementById(id); };
async function draw() {
  const cfg = await getCfg();
  const b = $("mode");
  b.textContent = cfg.mode === "on" ? (PT ? "Modo PS4: LIGADO (clique para desligar)" : "PS4 mode: ON (click to turn off)") : (PT ? "Modo PS4: desligado (clique para ligar)" : "PS4 mode: off (click to turn on)");
  b.className = cfg.mode === "on" ? "" : "off";
  $("opts").textContent = PT ? "Configurar endereço e código" : "Set the address and code";
  const st = $("st");
  st.className = ""; st.textContent = PT ? "Verificando o PS4…" : "Checking the PS4…";
  try {
    await ps4Fetch(cfg, "/api/state");
    st.className = "ok"; st.textContent = (PT ? "PS4 conectado: " : "PS4 connected: ") + baseUrl(cfg.addr);
  } catch (e) {
    st.className = "bad"; st.textContent = (PT ? "Sem conexão com o PS4: " : "No connection to the PS4: ") + e.message;
  }
}
$("mode").onclick = async function () {
  const cfg = await getCfg();
  await chrome.storage.local.set({ mode: cfg.mode === "on" ? "off" : "on" });
  draw();
};
$("opts").onclick = function () { chrome.runtime.openOptionsPage(); };
draw();
