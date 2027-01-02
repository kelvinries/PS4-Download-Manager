/* Tema Vidro: ondas, widgets e o vidro que enche. Só lê o que a página já tem (state, t); não chama a API. */
(function () {
  function el2(html) { var d = document.createElement("div"); d.innerHTML = html; return d.firstChild; }
  function onda(cls, a, b, c1, c2) {
    return '<svg class="' + cls + '" viewBox="0 0 1200 400" preserveAspectRatio="none" aria-hidden="true"><defs><linearGradient id="g' + cls + '" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="' + c1 + '"/><stop offset="1" stop-color="' + c2 + '"/></linearGradient></defs><path d="' + a + " L" + b + ' Z" fill="url(#g' + cls + ')"/><path d="' + a + '" fill="none" stroke="#b9d0f2" stroke-opacity=".5" stroke-width="2.2" vector-effect="non-scaling-stroke"/><path d="M' + b + '" fill="none" stroke="#b9d0f2" stroke-opacity=".28" stroke-width="1.6" vector-effect="non-scaling-stroke"/></svg>';
  }
  document.body.insertBefore(el2('<div id="ondas" aria-hidden="true">' +
    onda("o1", "M0 170 C200 40 380 60 600 190 S1000 330 1200 90", "1200 230 C1000 420 800 330 600 270 S200 190 0 300", "rgba(70,112,178,.62)", "rgba(38,70,122,.3)") +
    onda("o2", "M0 230 C260 330 420 120 640 120 S1020 260 1200 160", "1200 290 C1000 370 820 230 620 240 S240 420 0 340", "rgba(48,86,148,.5)", "rgba(84,128,196,.4)") + "</div>"), document.body.firstChild);
  document.querySelector(".logo").innerHTML = '<svg viewBox="0 0 104 104"><defs><linearGradient id="v1" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#8396b3"/><stop offset=".5" stop-color="#4a628c"/><stop offset="1" stop-color="#5674a6"/></linearGradient><linearGradient id="v2" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#fff"/><stop offset=".45" stop-color="#9fb2cf"/><stop offset="1" stop-color="#e6ecf6"/></linearGradient></defs><rect x="1.5" y="1.5" width="101" height="101" rx="26" fill="url(#v1)" stroke="url(#v2)" stroke-width="2"/><g fill="none" stroke="#f9f6ee" stroke-width="9.6" stroke-linecap="round" stroke-linejoin="round"><path d="M52 24v41M33 46l19 19 19-19M29 82h46"/></g></svg>';

  /* the wavy edge of the liquid: repeats every 60 px, so sliding it by 60 never jumps */
  var W = '<svg viewBox="0 0 18 600" preserveAspectRatio="xMinYMin slice" aria-hidden="true"><path d="M0 0H7' + [0, 1, 2, 3, 4, 5, 6, 7, 8, 9].map(function (k) { var y = k * 60; return " C15 " + (y + 12) + " 15 " + (y + 20) + " 8 " + (y + 30) + " S-1 " + (y + 48) + " 7 " + (y + 60); }).join("") + ' H0Z"/></svg>';
  function veste(lista) {
    Array.prototype.forEach.call(lista.children, function (dl) {
      if (!dl.classList.contains("dl") || dl.classList.contains("com-vidro")) return;
      var bar = dl.querySelector(".bar"), fill = bar && bar.firstChild;
      if (!fill) return;
      var st = bar.className.replace("bar", "").trim(), pct = Math.max(0, Math.min(100, parseFloat(fill.style.width) || 0));
      dl.classList.add("com-vidro"); dl.dataset.st = st;
      dl.style.setProperty("--fase", -(Date.now() % 2400) + "ms");
      var q = document.createElement("div"); q.className = "liq"; q.style.width = pct + "%";
      if (pct > 0 && pct < 100) q.innerHTML = W;
      var p = document.createElement("div"); p.className = "pct"; p.innerHTML = Math.floor(pct) + "<small>%</small>";
      dl.insertBefore(p, dl.firstChild); dl.insertBefore(q, dl.firstChild);
    });
  }
  ["dl-list", "tb-list"].forEach(function (id) {
    var l = document.getElementById(id); if (!l) return;
    new MutationObserver(function () { veste(l); }).observe(l, { childList: true }); veste(l);
  });

  var page = document.getElementById("page-dl"), lista = document.getElementById("dl-list"), phone = document.getElementById("phone-card"), novo = document.getElementById("new-card");
  if (!page || !lista) return;
  lista.parentNode.classList.add("c-lista");
  if (typeof TV !== "undefined" && !TV && phone && novo) novo.parentNode.insertBefore(phone, novo.nextSibling);
  var C = 2 * Math.PI * 28, N = 30, H = [];
  var w = el2('<div id="widgets"><div class="w"><div class="rot"></div><div class="mb"></div><div class="num"><span></span><small></small></div><div class="barras"></div></div>' +
    '<div class="w"><svg class="ring" viewBox="0 0 66 66"><circle class="tr" cx="33" cy="33" r="28"/><circle class="pr" cx="33" cy="33" r="28" transform="rotate(-90 33 33)"/><path d="M33 22v18m-7-7l7 7 7-7" fill="none" stroke="#fff" stroke-width="3.4" stroke-linecap="round" stroke-linejoin="round"/></svg><div class="num"><span></span><small>%</small></div></div>' +
    '<div class="w creme"><div class="rot"></div><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><circle cx="12" cy="12" r="9"/><path d="M12 7v5l3.4 2"/></svg><div class="num"><span></span></div></div></div>');
  page.insertBefore(w, page.firstChild);
  var a = w.children[0], b = w.children[1], c = w.children[2], bs = a.querySelector(".barras");
  while (H.length < N) { H.push(0); bs.appendChild(document.createElement("i")); }
  function txt(p, q, s) { p.querySelector(q).textContent = s; }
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
    var top = Math.max.apply(null, H) || 1, pct = size > 0 ? done * 100 / size : 0;
    var u = v >= 1e9 ? [v / 1e9, "GB/s", 2] : v >= 1e6 || !v ? [v / 1e6, "MB/s", v >= 1e8 ? 0 : 1] : [v / 1e3, "KB/s", 0];
    H.forEach(function (x, k) { bs.children[k].style.height = (x / top * 100).toFixed(1) + "%"; });
    txt(a, ".rot", t("speed")); txt(a, ".num span", u[0].toFixed(v ? u[2] : 0)); txt(a, ".num small", u[1]);
    txt(a, ".mb", v ? (v * 8 / 1e6).toFixed(0) + " Mbps" : "");
    txt(b, ".num span", Math.floor(pct));
    var p = b.querySelector(".pr");
    p.style.strokeDasharray = (C * pct / 100).toFixed(1) + " " + C.toFixed(1); p.style.display = pct > 0 ? "" : "none";
    txt(c, ".rot", t("left")); txt(c, ".num span", curto(Math.floor(eta)));
  }
  setInterval(atualiza, 1000); setTimeout(atualiza, 300);
})();
