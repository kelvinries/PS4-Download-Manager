/* Tema Ondas: o painel do alto (velocidade, gráfico, quanto, falta e a barra de tudo), as ondas do cartão do celular e o rodapé. Só lê o que a página já tem; não chama a API. */
(function () {
  function el2(html) { var d = document.createElement("div"); d.innerHTML = html; return d.firstChild; }
  var page = document.getElementById("page-dl"), fone = document.getElementById("phone-card"), N = 60, H = [];
  if (!page || !fone) return;
  while (H.length < N) H.push(0);
  var w = el2('<div id="alto"><div class="vel"><span class="rot"></span><b></b> <small></small></div><svg class="graf" viewBox="0 0 600 100" preserveAspectRatio="none" aria-hidden="true"><defs><linearGradient id="o1" x2="0" y2="1"><stop stop-color="#1c86ff" stop-opacity=".75"/><stop offset="1" stop-color="#0a4fd8" stop-opacity=".05"/></linearGradient></defs><path fill="url(#o1)"/><path fill="none" stroke="#5cb6ff" stroke-width="2.500" vector-effect="non-scaling-stroke"/></svg>' +
    '<div class="pct"><span class="rot"></span><b></b> <small>%</small></div><div class="fal"><span class="rot"></span><b></b></div><div class="tudo"><i></i></div></div>');
  page.insertBefore(w, page.firstChild);
  fone.appendChild(el2('<svg class="ondas" viewBox="0 0 800 200" preserveAspectRatio="xMaxYMid slice" aria-hidden="true"><defs><linearGradient id="o2" x2="1" y2="1"><stop stop-color="#1f7dff" stop-opacity=".1"/><stop offset=".5" stop-color="#1467f5" stop-opacity=".75"/><stop offset="1" stop-color="#0836b0" stop-opacity=".3"/></linearGradient><linearGradient id="o3" x2="1" y2="0"><stop stop-color="#2f95ff" stop-opacity=".75"/><stop offset="1" stop-color="#0b3fc4" stop-opacity=".1"/></linearGradient></defs>' +
    '<path d="M250 200C420 190 500 20 720 0H800V60C640 70 560 200 420 200z" fill="url(#o2)"/><path d="M180 200C300 110 420 90 520 130S700 210 800 150V200z" fill="url(#o3)"/><path d="M180 200C300 110 420 90 520 130S700 210 800 150M250 200C420 190 500 20 720 0" fill="none" stroke="#6fc0ff" stroke-opacity=".75" stroke-width="1.500"/>' +
    '<g fill="none" stroke="#5aaeff" stroke-opacity=".7" stroke-width="3"><path d="M430 52l15 26h-30z"/><circle cx="520" cy="96" r="13"/><path d="M590 116l20 20m0-20l-20 20"/></g>' +
    '<g transform="translate(655 42) scale(.225)" fill="#9fd0ff" fill-opacity=".55"><path d="M232 104a12 12 0 0 1 12-12h24a12 12 0 0 1 12 12v146h114L256 392 118 250h114z"/><rect x="108" y="420" width="296" height="32" rx="16"/></g></svg>'));
  var TX = { pt: ["Criado por", "Projeto no GitHub"], en: ["Created by", "Project on GitHub"], tr: ["Geliştiren", "GitHub'daki proje"] };
  var pe = el2('<div id="pe"><span>PS4 Download Manager <em>&bull;</em> <i></i> <b>Kelvin Ries</b> <u>&hearts;</u></span><a target="_blank" rel="noopener" href="https://github.com/kelvinries/PS4-Download-Manager"></a></div>');
  document.getElementById("foot").appendChild(pe);
  function txt(q, s) { var e = w.querySelector(q); if (e.textContent !== String(s)) e.textContent = s; }
  function curto(s) {
    if (s < 0) return "\u2013";
    var h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), x = s % 60;
    return h ? h + "h" + (m < 10 ? "0" : "") + m : m + ":" + (x < 10 ? "0" : "") + x;
  }
  function atualiza() {
    var v = 0, done = 0, size = 0, eta = -1;
    ((typeof state !== "undefined" && state && state.downloads) || []).forEach(function (d) {
      if (d.state !== "running") return;
      v += d.speed || 0;
      if (d.size > 0) { done += d.done; size += d.size; }
      if (d.eta > eta) eta = d.eta;
    });
    H.push(v); H.shift();
    var top = Math.max.apply(null, H) || 1, pct = size > 0 ? done * 100 / size : 0, d = "", y = 0, L = 600 / (N - 1);
    var u = v >= 1e9 ? [v / 1e9, "GB/s", 2] : v >= 1e6 || !v ? [v / 1e6, "MB/s", v >= 1e8 ? 0 : 1] : [v / 1e3, "KB/s", 0];
    H.forEach(function (q, k) { var px = k * L, z = 96 - q / top * 84; d += k ? "C" + (px - L / 2).toFixed(1) + " " + y.toFixed(1) + " " + (px - L / 2).toFixed(1) + " " + z.toFixed(1) + " " + px.toFixed(1) + " " + z.toFixed(1) : "M0 " + z.toFixed(1); y = z; });
    var p = w.querySelectorAll(".graf > path"); p[0].setAttribute("d", d + "V100H0Z"); p[1].setAttribute("d", d);
    txt(".vel .rot", t("speed")); txt(".vel b", u[0].toFixed(v ? u[2] : 0)); txt(".vel small", u[1]);
    txt(".pct .rot", v ? (v * 8 / 1e6).toFixed(0) + " Mbps" : "\u00a0"); txt(".pct b", Math.floor(pct));
    txt(".fal .rot", t("left")); txt(".fal b", curto(Math.floor(eta)));
    w.querySelector(".tudo i").style.width = pct + "%";
    var r = TX[typeof lang === "string" ? lang : "en"] || TX.en;
    pe.querySelector("i").textContent = r[0]; pe.querySelector("a").textContent = r[1];
  }
  setInterval(atualiza, 1000); setTimeout(atualiza, 300);
})();
