/* Tema Azul, "Largada": a faixa do alto (quanto, velocidade, falta). Só lê o que a página já tem (state, t); não chama a API. */
(function () {
  document.querySelector(".logo").innerHTML = '<svg viewBox="0 0 104 104"><defs><linearGradient id="z1" x2="1" y2="1"><stop stop-color="#1a74ec"/><stop offset="1" stop-color="#02306f"/></linearGradient></defs><rect x="2" y="2" width="100" height="100" rx="28" fill="url(#z1)" stroke="#fff" stroke-width="2.500"/><path d="M52 24v40M34 47l18 18 18-18M31 80h42" fill="none" stroke="#fff" stroke-width="7.500" stroke-linecap="round" stroke-linejoin="round"/></svg>';
  var page = document.getElementById("page-dl");
  if (!page) return;
  var w = document.createElement("div"), N = 40, H = [];
  w.id = "largada"; w.className = "vazia";
  w.innerHTML = '<div class="faixa"></div><div class="nome"><span class="rot"></span><b></b></div><div class="pct"><span></span><small>%</small></div>' +
    '<div class="dados"><div><span class="rot"></span><b><span></span><small></small></b></div><div><span class="rot"></span><b></b></div><div><span class="rot"></span><b></b></div></div>' +
    '<svg class="pulso" viewBox="0 0 300 100" preserveAspectRatio="none"><path fill="none" stroke="#7cc0ff" stroke-width="3" vector-effect="non-scaling-stroke" stroke-linejoin="round"/></svg>';
  page.insertBefore(w, page.firstChild);
  while (H.length < N) H.push(0);
  function q(s) { return w.querySelector(s); }
  function curto(s) {
    if (s < 0) return "\u2013";
    var h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), x = s % 60;
    return h ? h + "h" + (m < 10 ? "0" : "") + m : m + ":" + (x < 10 ? "0" : "") + x;
  }
  function atualiza() {
    var v = 0, done = 0, size = 0, eta = -1, nome = "", n = 0;
    ((typeof state !== "undefined" && state && state.downloads) || []).forEach(function (d) {
      if (d.state !== "running") return;
      n++; v += d.speed || 0; nome = nome || d.name || d.host;
      if (d.size > 0) { done += d.done; size += d.size; }
      if (d.eta > eta) eta = d.eta;
    });
    H.push(v); H.shift();
    var pct = size > 0 ? Math.min(100, done * 100 / size) : 0, top = Math.max.apply(null, H) || 1, D = q(".dados").children;
    var u = v >= 1e9 ? [v / 1e9, "GB/s", 2] : v >= 1e6 || !v ? [v / 1e6, "MB/s", v >= 1e8 ? 0 : 1] : [v / 1e3, "KB/s", 0];
    w.className = n ? "" : "vazia";
    w.style.setProperty("--p", pct.toFixed(1));
    q(".nome .rot").textContent = n ? t("st_running") : "";
    q(".nome b").textContent = n ? nome + (n > 1 ? "  +" + (n - 1) : "") : t("no_downloads").split(".")[0];
    q(".pct span").textContent = Math.floor(pct);
    D[0].querySelector(".rot").textContent = t("speed"); D[0].querySelector("b span").textContent = u[0].toFixed(v ? u[2] : 0); D[0].querySelector("small").textContent = u[1];
    D[1].querySelector(".rot").textContent = t("left"); D[1].querySelector("b").textContent = curto(Math.floor(eta));
    D[2].querySelector(".rot").textContent = v ? (v * 8 / 1e6).toFixed(0) + " Mbps" : ""; D[2].querySelector("b").textContent = size > 0 ? t("of", { done: fmtBytes(done), size: fmtBytes(size) }) : "";
    q(".pulso path").setAttribute("d", H.map(function (x, k) { return (k ? "L" : "M") + (k * 300 / (N - 1)).toFixed(1) + " " + (96 - x / top * 88).toFixed(1); }).join(""));
  }
  setInterval(atualiza, 1000); setTimeout(atualiza, 300);
})();
