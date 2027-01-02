/* Tema Ouro, "Deserto": o sol do alto mostra quanto já baixou. Só lê o que a página já tem (state, t); não chama a API. */
(function () {
  document.querySelector(".logo").innerHTML = '<svg viewBox="0 0 100 100"><circle cx="50" cy="50" r="50" fill="#ffcf75"/><path d="M50 20v36M33 41l17 17 17-17" fill="none" stroke="#4a1c0a" stroke-width="9" stroke-linecap="round" stroke-linejoin="round"/><path d="M0 72C22 62 40 66 56 74S86 82 100 70V100H0Z" fill="#4a1c0a"/></svg>';
  var page = document.getElementById("page-dl"); if (!page) return;
  var s = '<svg class="dunas" viewBox="0 0 1600 230" preserveAspectRatio="none"><defs>', f = "", L = [[62, 26, 330, .4, "#a05a28", "#6e3419", "#582613"], [98, 40, 420, 2.4, "#d2843a", "#8c4a20", "#5c2a14"], [140, 44, 520, 4.1, "#eea648", "#9a5524", "#54260f"]];
  L.forEach(function (d, i) {
    var y = function (x) { return d[0] - d[1] * Math.pow(.5 + .5 * Math.sin(x / d[2] * 3.1 + d[3]), 1.35) - d[1] * .2 * Math.sin(x / d[2] * 7 + d[3] * 2); }, p = "", x, w = d[2] / 3.1;
    for (x = 0; x <= 1600; x += 16) p += (x ? "L" : "M") + x + " " + y(x).toFixed(1);
    s += '<linearGradient id="du' + i + '" x2="0" y2="1"><stop stop-color="' + d[4] + '"/><stop offset=".75" stop-color="' + d[5] + '"/></linearGradient><linearGradient id="so' + i + '"><stop stop-color="' + d[6] + '"/><stop offset=".45" stop-color="' + d[6] + '" stop-opacity=".9"/><stop offset="1" stop-color="' + d[6] + '" stop-opacity="0"/></linearGradient>';
    f += '<path d="' + p + 'V230H0Z" fill="url(#du' + i + ')"/>';
    for (var n = 0; n < 6; n++) { /* a crista: desce do alto e separa luz de sombra */
      var a = (n * 2 * Math.PI + Math.PI / 2 - d[3]) * w; if (a < -200 || a > 1700) continue;
      var e = "", g = "M" + a.toFixed(0) + " " + y(a).toFixed(1), h = 230 - y(a);
      for (x = a; x <= a + w * 3; x += 16) e = "L" + x.toFixed(0) + " " + y(x).toFixed(1) + e;
      f += '<path d="' + g + "C" + (a - h * .9).toFixed(0) + " " + (y(a) + h * .3).toFixed(0) + " " + (a - h * .3).toFixed(0) + " " + (y(a) + h * .6).toFixed(0) + " " + (a - h * 1.3).toFixed(0) + " 230H" + (a + w * 3).toFixed(0) + e + 'Z" fill="url(#so' + i + ')"/>';
    }
  });
  var est = "", r = 7; function rn() { r = r * 16807 % 2147483647; return r / 2147483647; }
  for (var i = 0; i < 90; i++) est += '<circle cx="' + (rn() * 100).toFixed(2) + '%" cy="' + (rn() * 62).toFixed(2) + '%" r="' + (.5 + rn() * .9).toFixed(1) + '" fill="#ffeed2" opacity="' + (.35 + rn() * .6).toFixed(2) + '"/>';
  var ceu = document.createElement("div"); ceu.id = "ceu"; ceu.setAttribute("aria-hidden", "true");
  ceu.innerHTML = '<svg class="astros" width="100%" height="100%">' + est + '</svg><svg class="arco"><path fill="none" stroke="#ffecc4" stroke-opacity=".42" stroke-width="2" stroke-linecap="round" stroke-dasharray="1 11"/></svg><div class="sol"></div>' + s + "</defs>" + f + "</svg>";
  document.body.insertBefore(ceu, document.body.firstChild);
  var w = document.createElement("div"); w.id = "dia"; w.className = "vazio"; w.innerHTML = '<div class="pct"></div><div class="txt"><div class="nome"></div><div class="mais"></div><div class="mais"></div></div>';
  page.insertBefore(w, page.firstChild);
  function onde(p) { var W = ceu.clientWidth, c = W <= 640, a = c ? .1 : .44, b = c ? .9 : .94, base = c ? 480 : 480, alto = c ? 148 : 335; return [(a + (b - a) * p) * W, base - alto * Math.sin(Math.PI * p)]; }
  function cor(a, b, k) { return "rgb(" + a.map(function (v, i) { return Math.round(v + (b[i] - v) * k); }) + ")"; }
  function curto(x) { if (x < 0) return "\u2013"; var h = Math.floor(x / 3600), m = Math.floor(x % 3600 / 60), q = x % 60; return h ? h + "h" + (m < 10 ? "0" : "") + m : m + ":" + (q < 10 ? "0" : "") + q; }
  function atualiza() {
    var v = 0, done = 0, size = 0, eta = -1, nome = "", n = 0;
    ((typeof state !== "undefined" && state && state.downloads) || []).forEach(function (d) { if (d.state !== "running") return; n++; v += d.speed || 0; nome = nome || d.name || d.host; if (d.size > 0) { done += d.done; size += d.size; } if (d.eta > eta) eta = d.eta; });
    var p = size > 0 ? Math.min(1, done / size) : 0, xy = onde(p), al = n ? Math.sin(Math.PI * p) : 0, k = Math.max(0, Math.min(1, al / .7)), S = ceu.style, m = w.querySelectorAll(".mais"), pa = "";
    k = k * k * (3 - 2 * k); w.className = n ? "" : "vazio";
    w.querySelector(".pct").textContent = Math.floor(p * 100) + "%"; w.querySelector(".nome").textContent = n ? nome + (n > 1 ? "  +" + (n - 1) : "") : t("no_downloads").split(".")[0];
    m[0].textContent = n ? fmtBytes(v) + "/s \u00b7 " + t("left").toLowerCase() + " " + curto(Math.floor(eta)) : ""; m[1].textContent = n && size > 0 ? fmtBytes(done) + " " + t("of", { done: "", size: fmtBytes(size) }).trim() : "";
    S.setProperty("--x", xy[0].toFixed(0) + "px"); S.setProperty("--y", xy[1].toFixed(0) + "px"); S.setProperty("--noite", (1 - k).toFixed(2)); S.setProperty("--luz", (.62 + .38 * k).toFixed(2));
    S.setProperty("--c1", cor([16, 12, 28], [70, 38, 30], k)); S.setProperty("--c2", cor([56, 26, 40], [146, 82, 40], k)); S.setProperty("--c3", cor([176, 70, 38], [228, 142, 62], k)); S.setProperty("--sol", cor([255, 160, 84], [255, 249, 228], Math.min(1, al * 2)));
    ceu.querySelector(".sol").style.display = ceu.querySelector(".arco").style.display = n ? "" : "none";
    for (var i = 0; i <= 60; i++) { var q = onde(i / 60); pa += (i ? "L" : "M") + q[0].toFixed(0) + " " + q[1].toFixed(0); } ceu.querySelector(".arco path").setAttribute("d", pa);
  }
  setInterval(atualiza, 1000); ceu.className = "ja"; setTimeout(function () { atualiza(); setTimeout(function () { ceu.className = ""; }, 1500); }, 300); addEventListener("resize", atualiza);
})();
