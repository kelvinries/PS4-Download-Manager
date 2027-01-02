/* Tema Painel: o menu do lado (Início, Configurações, Sobre), a faixa do alto e o rodapé. Só mostra e esconde o que a página já tem; não chama a API. */
(function () {
  var $2 = function (i) { return document.getElementById(i); };
  function el2(html) { var d = document.createElement("div"); d.innerHTML = html; return d.firstChild; }
  var TX = {
    pt: { home: "Início", cfg: "Configurações", about: "Sobre", on: "PS4 conectado", off: "PS4 sem resposta", tag: "Cole o link aqui e o PS4 baixa sozinho.", by: "Criado por", git: "Projeto no GitHub", text: "Baixe direto no PS4, pelo celular ou PC." },
    en: { home: "Home", cfg: "Settings", about: "About", on: "PS4 connected", off: "PS4 not answering", tag: "Paste the link here and the PS4 downloads it.", by: "Created by", git: "Project on GitHub", text: "Download straight to the PS4, from a phone or PC." },
    tr: { home: "Ana sayfa", cfg: "Ayarlar", about: "Hakkında", on: "PS4 bağlı", off: "PS4 yanıt vermiyor", tag: "Bağlantıyı buraya yapıştırın, PS4 indirsin.", by: "Geliştiren", git: "GitHub'daki proje", text: "Telefondan veya bilgisayardan doğrudan PS4'e indirin." }
  };
  function x(k) { return (TX[typeof lang === "string" ? lang : "en"] || TX.en)[k]; }
  var REPO = "https://github.com/kelvinries/PS4-Download-Manager";
  var ico = function (p) { return '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">' + p + "</svg>"; };
  var SETA = '<svg viewBox="0 0 512 512" aria-hidden="true"><rect x="232" y="92" width="48" height="170" rx="12" fill="#fff"/><path d="M118 250h276L256 392z" fill="#fff"/><rect x="108" y="420" width="296" height="32" rx="16" fill="#fff"/></svg>';
  var page = $2("page-dl"), main = document.querySelector("main"), fone = $2("phone-card");
  if (!page || !main || !fone) return;
  var lado = el2('<aside id="lado"><button type="button" data-x="home">' + ico('<path d="M3 11l9-8 9 8M5 9.500V21h5v-6h4v6h5V9.500"/>') + '<span></span></button><button type="button" data-x="cfg">' +
    ico('<circle cx="12" cy="12" r="3.200"/><path d="M12 2.500v3M12 18.500v3M2.500 12h3M18.500 12h3M5.300 5.300l2.100 2.100M16.600 16.600l2.100 2.100M5.300 18.700l2.100-2.100M16.600 7.400l2.100-2.100"/>') + '<span></span></button><button type="button" data-x="about">' +
    ico('<circle cx="12" cy="12" r="9"/><path d="M12 11v5.500M12 7.600v.1"/>') + '<span></span></button><div class="lig"><i></i><b></b><small></small></div></aside>');
  main.parentNode.insertBefore(lado, main);
  var faixa = el2('<div id="faixa"><div class="marca"><div class="tile">' + SETA + '</div><div><strong>PS4 Download Manager</strong><p></p></div></div></div>');
  page.insertBefore(faixa, page.firstChild); faixa.appendChild(fone);
  var pe = el2('<div id="pe"><span>PS4 Download Manager <em>&bull;</em> <i></i> <b>Kelvin Ries</b> <u>&hearts;</u></span><a target="_blank" rel="noopener"></a></div>');
  pe.querySelector("a").href = REPO; $2("foot").appendChild(pe);
  var bt = lado.querySelectorAll("button");
  function cfg(on) { document.body.classList.toggle("cfg", on); marca(); }
  function marca() {
    var c = document.body.classList.contains("cfg"), dl = !page.hidden;
    bt[0].classList.toggle("sel", dl && !c); bt[1].classList.toggle("sel", dl && c);
  }
  bt[0].onclick = function () { showTab("dl"); cfg(false); window.scrollTo(0, 0); };
  bt[1].onclick = function () { showTab("dl"); ["opt-card", "pw-card", "tb-card"].forEach(function (i) { $2(i).open = true; }); cfg(true); window.scrollTo(0, 0); };
  bt[2].onclick = function () {
    var n = el2('<div class="sobre"><p></p><p><span></span> <b>Kelvin Ries</b> &middot; <a target="_blank" rel="noopener" href="https://x.com/KelvinRies_">@KelvinRies_</a></p><p><a target="_blank" rel="noopener"></a></p></div>'), p = n.children;
    p[0].textContent = x("text"); p[1].firstChild.textContent = x("by"); p[2].firstChild.textContent = x("git"); p[2].firstChild.href = REPO;
    modal({ title: "PS4 Download Manager " + $2("ver").textContent, node: n, yes: t("ok"), no: null });
  };
  ["tab-dl", "tab-fs", "tab-pkg", "show-log"].forEach(function (i) { $2(i).addEventListener("click", function () { cfg(false); }); });
  function escreve(e, s) { if (e.textContent !== s) e.textContent = s; }
  function atualiza() {
    for (var i = 0; i < 3; i++) escreve(bt[i].querySelector("span"), x(bt[i].getAttribute("data-x")));
    var on = typeof lastAnswer === "undefined" || Date.now() - lastAnswer < 8000;
    lado.querySelector(".lig").classList.toggle("off", !on);
    escreve(lado.querySelector(".lig b"), x(on ? "on" : "off")); escreve(lado.querySelector(".lig small"), $2("ver").textContent);
    escreve(faixa.querySelector(".marca p"), x("tag")); escreve(pe.querySelector("i"), x("by")); escreve(pe.querySelector("a"), x("git"));
    marca();
  }
  setInterval(atualiza, 1000); atualiza(); setTimeout(atualiza, 300);
})();
