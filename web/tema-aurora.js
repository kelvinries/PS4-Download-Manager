/* Tema Aurora, "Portal": o túnel do alto (quanto, velocidade, falta, baixado). Só lê o que a página já tem (state, t); não chama a API. */
(function () {
  document.querySelector(".logo").innerHTML = '<span class="aro"></span><svg viewBox="0 0 100 100"><defs><linearGradient id="r1" x1=".3" x2=".6" y2="1"><stop stop-color="#d6f6ff"/><stop offset=".35" stop-color="#46cbff"/><stop offset="1" stop-color="#1263ff"/></linearGradient><linearGradient id="r2" gradientUnits="userSpaceOnUse" x1="26" x2="74"><stop stop-color="#1a6cff"/><stop offset="1" stop-color="#a84ff5"/></linearGradient></defs><path d="M50 24v40M32 44l18 20 18-18" fill="none" stroke="url(#r1)" stroke-width="9.500" stroke-linecap="round" stroke-linejoin="round"/><path d="M28 80h44" stroke="url(#r2)" stroke-width="9.500" stroke-linecap="round"/></svg>';
  var page = document.getElementById("page-dl"), N = 40, H = [], M = 20, r = "";
  if (!page) return;
  function caixa(i, extra) { /* a moldura i, de dentro para fora */
    var k = Math.pow(i / (M - 1), 1.75), w = 118 + k * 124, h = 108 + k * 102;
    return '<rect x="' + (-w).toFixed(1) + '" y="' + (-h).toFixed(1) + '" width="' + (2 * w).toFixed(1) + '" height="' + (2 * h).toFixed(1) + '" rx="' + (44 + k * 22).toFixed(0) + '" pathLength="100" ' + extra + '/>';
  }
  for (var i = 0; i < M; i++) r += caixa(i, 'class="' + (i % 2 ? "" : "par") + '"');
  var w = document.createElement("div"); w.id = "portal"; w.className = "vazio";
  w.innerHTML = '<div class="lado"><div><span class="rot"></span><b><span></span><small></small></b></div><div><span class="rot"></span><b></b></div></div>' +
    '<div class="meio"><svg class="tunel" viewBox="-250 -220 500 440"><defs><linearGradient id="pg" gradientUnits="userSpaceOnUse" x1="-200" y1="180" x2="200" y2="-180"><stop stop-color="#a84ff5"/><stop offset=".5" stop-color="#3a5bff"/><stop offset="1" stop-color="#45c8ff"/></linearGradient></defs><g transform="skewY(1.6)">' + r + '<g class="luzes"></g></g></svg><div class="pct"><span></span><small>%</small></div></div>' +
    '<div class="lado"><div class="x"><b><span></span><small></small></b><span class="rot"></span></div><svg class="linha" viewBox="0 0 300 100" preserveAspectRatio="none"><defs><linearGradient id="r3" gradientUnits="userSpaceOnUse" x1="0" x2="300"><stop stop-color="#8a2cf0" stop-opacity="0"/><stop offset=".3" stop-color="#6a3cf4"/><stop offset=".6" stop-color="#1468ff"/><stop offset="1" stop-color="#45c8ff"/></linearGradient></defs><path fill="none" stroke="url(#r3)" stroke-width="2.500" vector-effect="non-scaling-stroke"/></svg></div><div class="nome"></div>';
  page.insertBefore(w, page.firstChild);
  var q = w.querySelectorAll(".lado > div"), fr = w.querySelectorAll(".tunel > g > rect"), luz = w.querySelector(".luzes"), ult = -1;
  while (H.length < N) H.push(0);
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
    var pct = size > 0 ? Math.min(100, done * 100 / size) : 0, top = Math.max.apply(null, H) || 1, a = Math.max(0, Math.floor(pct * M / 100) - 1);
    var u = v >= 1e9 ? [v / 1e9, "GB/s", 2] : v >= 1e6 || !v ? [v / 1e6, "MB/s", v >= 1e8 ? 0 : 1] : [v / 1e3, "KB/s", 0];
    w.className = n ? "" : "vazio";
    w.querySelector(".nome").textContent = n ? nome + (n > 1 ? "  +" + (n - 1) : "") : t("no_downloads").split(".")[0];
    w.querySelector(".pct span").textContent = Math.floor(pct);
    q[0].querySelector(".rot").textContent = t("speed"); q[0].querySelector("b span").textContent = u[0].toFixed(v ? u[2] : 0); q[0].querySelector("small").textContent = u[1];
    q[1].querySelector(".rot").textContent = t("left"); q[1].querySelector("b").textContent = curto(Math.floor(eta));
    q[2].querySelector(".rot").textContent = size > 0 ? t("of", { done: "", size: fmtBytes(size) }).trim() : ""; var f = fmtBytes(done).split(" "); q[2].querySelector("b span").textContent = f[0]; q[2].querySelector("small").textContent = f[1] || "";
    w.querySelector(".linha path").setAttribute("d", H.map(function (x, k) { return (k ? "L" : "M") + (k * 300 / (N - 1)).toFixed(1) + " " + (96 - x / top * 88).toFixed(1); }).join(""));
    if (a === ult) return;
    ult = a;
    for (var k = 0; k < M; k++) { fr[k].setAttribute("class", (k % 2 || k === a ? "" : "par ") + (k <= a ? "on" : "") + (k === a ? " ult" : "")); fr[k].style.opacity = k <= a ? (.3 + .7 * (k + 1) / (a + 1)).toFixed(2) : ""; }
    luz.innerHTML = caixa(a, 'class="luz1"') + caixa(a, 'class="luz2"');
  }
  setInterval(atualiza, 1000); setTimeout(atualiza, 300);
})();
