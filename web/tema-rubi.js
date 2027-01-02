/* Tema Rubi, "Árvore": cada parte baixada é um punhado de folhas. Só lê o que a página já tem (state, t); não chama a API.
 * O que se mexe o tempo todo (pétalas) é só transform; a árvore só é redesenhada enquanto nascem folhas. */
(function () {
  var FOLHA = "M0 9C-3 2-11-1-9.5-5.5Q-4.5-10 0-5.5Q4.5-10 9.5-5.5C11-1 3 2 0 9Z";
  var flor = ""; for (var z = 0; z < 5; z++) flor += '<path d="M0 2C-5-1-9.500-6-7.500-10.500Q-3.500-14 0-10.800Q3.500-14 7.500-10.500C9.500-6 5-1 0 2Z" transform="rotate(' + z * 72 + ')"/>';
  document.querySelector(".logo").innerHTML = '<svg viewBox="-14 -13.500 28 28"><g fill="#ff7ba3">' + flor + '</g><path d="M0-7V5M-4.600.6L0 5.200 4.600.6" fill="none" stroke="#3a0614" stroke-width="2.500" stroke-linecap="round" stroke-linejoin="round"/></svg>';
  var page = document.getElementById("page-dl"); if (!page) return;
  var ce = document.createElement("div"); ce.id = "lago"; ce.setAttribute("aria-hidden", "true");
  var r = 11; function rn() { r = r * 16807 % 2147483647; return r / 2147483647; }
  var est = "", pet = "", i; for (i = 0; i < 70; i++) est += '<circle cx="' + (rn() * 100).toFixed(2) + '%" cy="' + (rn() * 70).toFixed(2) + '%" r="' + (.4 + rn() * .8).toFixed(1) + '" fill="#ffe0e8" opacity="' + (.3 + rn() * .5).toFixed(2) + '"/>';
  for (i = 0; i < 12; i++) pet += '<i style="left:' + (8 + rn() * 84).toFixed(1) + '%;animation-duration:' + (7 + rn() * 5).toFixed(1) + 's;animation-delay:-' + (rn() * 12).toFixed(1) + 's"><svg viewBox="-12 -11 24 22" width="' + (11 + rn() * 7).toFixed(0) + '"><path d="' + FOLHA + '" fill="' + ["#ff7ba3", "#ffb9cc", "#ffe0e8"][i % 3] + '"/></svg></i>';
  ce.innerHTML = '<svg class="est" width="100%" height="100%">' + est + '</svg><svg class="serra" viewBox="0 0 1600 60" preserveAspectRatio="none"><path d="M0 34C120 20 210 26 330 18S560 30 680 14 900 26 1010 24 1240 8 1350 16 1530 30 1600 20V60H0Z" fill="#2c0613"/></svg><div class="agua"></div><canvas class="refl"></canvas><canvas class="arv"></canvas><div class="petalas">' + pet + "</div>";
  document.body.insertBefore(ce, document.body.firstChild);
  var w = document.createElement("div"); w.id = "flor"; w.className = "vazio"; w.innerHTML = '<div class="txt"><div class="nome"></div><div class="pct"></div><div class="mais"></div><div class="mais"></div></div>';
  page.insertBefore(w, page.firstChild);
  var A = ce.querySelector(".arv"), F = ce.querySelector(".refl"), a = A.getContext("2d"), f = F.getContext("2d"), fixo = document.createElement("canvas"), b = fixo.getContext("2d"), K = Math.min(2, window.devicePixelRatio || 1);
  var G = [], L = [], S = 0, n0 = 0, nasce = [], alvo = 0, tem = 0, anda = 0, calmo = window.matchMedia && matchMedia("(prefers-reduced-motion: reduce)").matches, P2 = window.Path2D ? new Path2D(FOLHA) : null;
  function mix(p, q, k) { k = k < 0 ? 0 : k > 1 ? 1 : k; return p.map(function (v, j) { return v + (q[j] - v) * k; }); }
  (function () { /* galhos e folhas numa caixa de 1000 x 800, com a raiz em 500,800 */
    var D = 6;
    function galho(x, y, an, c, e, d) {
      var q = (rn() - .5) * .5, x1 = x + Math.cos(an + q) * c * .5, y1 = y + Math.sin(an + q) * c * .5, x2 = x1 + Math.cos(an - q * .6) * c * .5, y2 = y1 + Math.sin(an - q * .6) * c * .5, j, n, s, na;
      G.push([x, y, x1, y1, x2, y2, e]);
      if (d <= 2) for (j = 0; j < (d ? d == 1 ? 6 : 4 : 9); j++) { s = rn(); L.push([x + (x2 - x) * s + (rn() - .5) * 62, y + (y2 - y) * s + (rn() - .5) * 54]); }
      if (d > 0) for (n = d > D - 2 ? 3 : rn() < .5 ? 3 : 2, j = 0; j < n; j++) { s = (j - (n - 1) / 2) * (.62 + .2 * rn()) + (rn() - .5) * .24; na = an + s; na += (-Math.PI / 2 - na) * .07; galho(x2, y2, na, c * (.72 + .11 * rn()), e * (.6 + .08 * rn()), d - 1); }
    }
    galho(500, 800, -Math.PI / 2 + .04, 205, 42, D);
    var x0 = 0, k; L.forEach(function (v) { x0 = Math.max(x0, Math.abs(v[0] - 500) / 484, (800 - v[1]) / 784); }); k = 1 / x0; /* cabe inteira na caixa */
    G.forEach(function (v) { for (var j = 0; j < 6; j += 2) { v[j] = 500 + (v[j] - 500) * k; v[j + 1] = 800 + (v[j + 1] - 800) * k; } v[6] *= k; }); L.forEach(function (v) { v[0] = 500 + (v[0] - 500) * k; v[1] = 800 + (v[1] - 800) * k; });
    L = L.map(function (v) { var h = (800 - v[1]) / 800, l = .42 + 1.5 * (h - .45) + .35 * (500 - v[0]) / 800, z = rn(), c = mix([104, 11, 42], [236, 70, 122], l * .85 + z * .35 - .1); if (z > .9 && l > .6) c = [255, 214, 222]; return [v[0], v[1], 1.15 * (.75 + .6 * rn()), rn() * 6.28, c[0] > 250 ? 13 : Math.round(12 * (c[0] - 104) / 132), Math.hypot(v[0] - 500, (v[1] - 390) * 1.15) + rn() * 130]; }).sort(function (p, q) { return p[5] - q[5]; });
  })();
  /* as folhas prontas: 14 tons x 16 giros */
  var AT = document.createElement("canvas"), C = 48; AT.width = C * 16; AT.height = C * 14;
  (function () { var c = AT.getContext("2d"), q, g, o, u, e = C / 26; for (q = 0; q < 14; q++) for (g = 0; g < 16; g++) { o = Math.cos(g * Math.PI / 8) * e; u = Math.sin(g * Math.PI / 8) * e; c.setTransform(o, u, -u, o, C * (g + .5), C * (q + .5)); c.fillStyle = q == 13 ? "#ffd6de" : "rgb(" + mix([112, 12, 46], [255, 74, 132], q / 12).map(Math.round) + ")"; c.fill(P2); } })();
  function folha(c, v, k) { var q = 26 * v[2] * k; if (q > 0) c.drawImage(AT, ((v[3] * 8 / Math.PI + .5) & 15) * C, v[4] * C, C, C, v[0] - q / 2, v[1] - q / 2, q, q); }
  function base() {
    b.setTransform(1, 0, 0, 1, 0, 0); b.clearRect(0, 0, fixo.width, fixo.height); b.setTransform(S, 0, 0, S, 0, 0); b.lineCap = "round";
    G.forEach(function (v) { b.strokeStyle = v[6] > 9 ? "#25050f" : "#430d20"; b.lineWidth = v[6]; b.beginPath(); b.moveTo(v[0], v[1]); b.quadraticCurveTo(v[2], v[3], v[4], v[5]); b.stroke(); if (v[6] > 3) { var e = v[6]; b.strokeStyle = "rgba(255,140,172,.42)"; b.lineWidth = e * .16; b.beginPath(); b.moveTo(v[0] - e * .34, v[1]); b.quadraticCurveTo(v[2] - e * .32, v[3], v[4] - e * .24, v[5]); b.stroke(); } });
    for (var j = 0; j < n0; j++) folha(b, L[j], 1);
  }
  function tamanho() {
    var c = ce.clientWidth <= 640, larg = c ? 330 : Math.min(600, ce.clientWidth * .44), W = Math.round(larg * K), H = Math.round(larg * .8 * K);
    if (A.width === W) return; A.width = F.width = fixo.width = W; A.height = F.height = fixo.height = H; S = W / 1000;
    [A, F].forEach(function (x) { x.style.width = larg + "px"; x.style.height = larg * .8 + "px"; }); n0 += nasce.length; nasce = []; base(); pinta();
  }
  function pinta() {
    var W = A.width, H = A.height, y, d, k = Math.max(1, Math.round(1.5 * K)), ag = Math.round(H * .3);
    a.setTransform(1, 0, 0, 1, 0, 0); a.clearRect(0, 0, W, H); a.drawImage(fixo, 0, 0); a.setTransform(S, 0, 0, S, 0, 0);
    nasce.forEach(function (x) { folha(a, L[x[0]], x[2]); });
    f.clearRect(0, 0, W, H); for (y = 0; y < ag; y += k) { d = H - k - y * 3.2; if (d < 0) break; f.drawImage(A, 0, d, W, k, Math.sin(y / K * .5 + Math.sin(y / K * .13) * 3) * (1 + y / K * .05) * K, y, W, k); }
  }
  function quadro(t) { /* uma folha leva 0,7 s para abrir */
    var fim = 0; nasce.forEach(function (x) { if (!x[1]) x[1] = t + x[3]; var k = Math.max(0, Math.min(1, (t - x[1]) / 700)); x[2] = 1 - Math.pow(1 - k, 3); if (k >= 1) fim++; });
    while (nasce.length && nasce[0][2] >= 1) { b.setTransform(S, 0, 0, S, 0, 0); folha(b, L[nasce.shift()[0]], 1); n0++; }
    pinta(); if (nasce.length) requestAnimationFrame(quadro); else anda = 0;
  }
  function cresce(p) {
    var m = Math.round(L.length * p), q = n0 + nasce.length, j, n = m - q;
    if (n < 0 || calmo) { n0 = m; nasce = []; base(); pinta(); return; }
    if (!n) return;
    for (j = 0; j < n; j++) nasce.push([q + j, 0, 0, j / n * (q ? 900 : 1700)]);
    if (!anda) { anda = 1; requestAnimationFrame(quadro); }
  }
  function curto(x) { if (x < 0) return "\u2013"; var h = Math.floor(x / 3600), m = Math.floor(x % 3600 / 60), q = x % 60; return h ? h + "h" + (m < 10 ? "0" : "") + m : m + ":" + (q < 10 ? "0" : "") + q; }
  function atualiza() {
    var v = 0, done = 0, size = 0, eta = -1, nome = "", n = 0, m = w.querySelectorAll(".mais");
    ((typeof state !== "undefined" && state && state.downloads) || []).forEach(function (d) { if (d.state !== "running") return; n++; v += d.speed || 0; nome = nome || d.name || d.host; if (d.size > 0) { done += d.done; size += d.size; } if (d.eta > eta) eta = d.eta; });
    var p = size > 0 ? Math.min(1, done / size) : 0; w.className = n ? "" : "vazio"; ce.className = n ? "" : "vazio";
    w.querySelector(".pct").textContent = Math.floor(p * 100) + "%"; w.querySelector(".nome").textContent = n ? nome + (n > 1 ? "  +" + (n - 1) : "") : t("no_downloads").split(".")[0];
    m[0].textContent = n ? fmtBytes(v) + "/s \u00b7 " + t("left").toLowerCase() + " " + curto(Math.floor(eta)) : ""; m[1].textContent = n && size > 0 ? fmtBytes(done) + " " + t("of", { done: "", size: fmtBytes(size) }).trim() : "";
    tamanho(); cresce(n ? p : 1);
  }
  setInterval(atualiza, 1000); setTimeout(atualiza, 300); addEventListener("resize", tamanho);
})();
