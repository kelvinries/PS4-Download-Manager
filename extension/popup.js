const $ = function (id) { return document.getElementById(id); };
async function draw() {
  const cfg = await getCfg();
  const b = $("mode");
  const on = cfg.mode === "on";
  b.textContent = "";
  const st1 = document.createElement("b"); st1.textContent = on ? tr("Modo PS4: LIGADO", "PS4 mode: ON", "PS4 modu: AÇIK") : tr("Modo PS4: desligado", "PS4 mode: off", "PS4 modu: kapalı");
  const st2 = document.createElement("small"); st2.textContent = on ? tr("clique para desligar", "click to turn off", "kapatmak için tıklayın") : tr("clique para ligar", "click to turn on", "açmak için tıklayın");
  b.append(st1, st2);
  b.className = cfg.mode === "on" ? "btn primary" : "btn";
  $("opts").textContent = tr("Configurar endereço e código", "Set the address and code", "Adres ve kodu ayarla");
  const st = $("st");
  st.className = "status"; st.textContent = tr("Verificando o PS4…", "Checking the PS4…", "PS4 kontrol ediliyor…");
  try {
    await ps4Fetch(cfg, "/api/state");
    st.className = "status ok"; st.textContent = tr("PS4 conectado: ", "PS4 connected: ", "PS4 bağlandı: ") + baseUrl(cfg.addr);
  } catch (e) {
    st.className = "status bad"; st.textContent = tr("Sem conexão com o PS4: ", "No connection to the PS4: ", "PS4 bağlantısı yok: ") + e.message;
  }
}
$("mode").onclick = async function () {
  const cfg = await getCfg();
  await chrome.storage.local.set({ mode: cfg.mode === "on" ? "off" : "on" });
  draw();
};
$("opts").onclick = function () { chrome.runtime.openOptionsPage(); };
draw();
