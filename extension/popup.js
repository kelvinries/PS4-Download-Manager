const $ = function (id) { return document.getElementById(id); };
async function draw() {
  const cfg = await getCfg();
  const b = $("mode");
  const on = cfg.mode === "on";
  b.textContent = "";
  const st1 = document.createElement("b"); st1.textContent = on ? (PT ? "Modo PS4: LIGADO" : "PS4 mode: ON") : (PT ? "Modo PS4: desligado" : "PS4 mode: off");
  const st2 = document.createElement("small"); st2.textContent = on ? (PT ? "clique para desligar" : "click to turn off") : (PT ? "clique para ligar" : "click to turn on");
  b.append(st1, st2);
  b.className = cfg.mode === "on" ? "btn primary" : "btn";
  $("opts").textContent = PT ? "Configurar endereço e código" : "Set the address and code";
  const st = $("st");
  st.className = "status"; st.textContent = PT ? "Verificando o PS4…" : "Checking the PS4…";
  try {
    await ps4Fetch(cfg, "/api/state");
    st.className = "status ok"; st.textContent = (PT ? "PS4 conectado: " : "PS4 connected: ") + baseUrl(cfg.addr);
  } catch (e) {
    st.className = "status bad"; st.textContent = (PT ? "Sem conexão com o PS4: " : "No connection to the PS4: ") + e.message;
  }
}
$("mode").onclick = async function () {
  const cfg = await getCfg();
  await chrome.storage.local.set({ mode: cfg.mode === "on" ? "off" : "on" });
  draw();
};
$("opts").onclick = function () { chrome.runtime.openOptionsPage(); };
draw();
