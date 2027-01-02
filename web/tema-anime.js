var MARCA_KI = "<svg viewBox=\"0 0 100 100\"><defs><linearGradient id=\"ki1\" x2=\"0\" y2=\"1\"><stop stop-color=\"#fff3b0\"/><stop offset=\".5\" stop-color=\"#ffc22e\"/><stop offset=\"1\" stop-color=\"#ff7a14\"/></linearGradient></defs><path d=\"M50 1C54 14 64 17 65 29 70 25 71 19 70 13 81 24 82 35 80 44 86 41 89 37 90 31 97 46 97 60 92 71 85 89 69 99 50 99S15 89 8 71C3 60 3 46 10 31 11 37 14 41 20 44 18 35 19 24 30 13 29 19 30 25 35 29 36 17 46 14 50 1Z\" fill=\"url(#ki1)\"/><path d=\"M50 36v34M33 56l17 17 17-17M34 86h32\" fill=\"none\" stroke=\"#3a1204\" stroke-width=\"9\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/></svg>";
/* Tema Anime: liga a cena aos downloads da página. Só lê o que a página já tem (state, t); não chama a API. */
(function () {
  document.querySelector(".logo").innerHTML = MARCA_KI;
  var page = document.getElementById("page-dl"); if (!page) return;
  var palco = document.createElement("div"); palco.id = "palco"; palco.setAttribute("aria-hidden", "true"); palco.innerHTML = '<div id="cena"><canvas width="16" height="9"></canvas></div>';
  document.body.insertBefore(palco, document.body.firstChild);
  var w = document.createElement("div"); w.id = "luta"; w.className = "vazio"; w.innerHTML = '<div class="pct"><span></span><small>%</small></div><div class="txt"><div class="nome"></div><div class="mais"></div><div class="mais"></div></div>';
  page.insertBefore(w, page.firstChild);
  var P = 0, R = document.documentElement.style, cena = document.getElementById("cena"), retr = null, prev = "";
  function curto(x) { if (x < 0) return "\u2013"; var h = Math.floor(x / 3600), m = Math.floor(x % 3600 / 60), q = x % 60; return h ? h + "h" + (m < 10 ? "0" : "") + m : m + ":" + (q < 10 ? "0" : "") + q; }
  function frac(d) { return d.state === "done" ? 1 : d.size > 0 ? Math.min(1, d.done / d.size) : 0; }
  function cor(k) { var L = [[0, [22, 14, 40], [66, 34, 66]], [.55, [20, 46, 104], [40, 84, 160]], [.72, [20, 48, 108], [44, 92, 170]], [1, [70, 40, 22], [168, 108, 50]]], i = 0; while (i < 2 && k > L[i + 1][0]) i++; var u = Math.min(1, (k - L[i][0]) / (L[i + 1][0] - L[i][0])); return [1, 2].map(function (c) { return L[i][c].map(function (v, j) { return Math.round(v + (L[i + 1][c][j] - v) * u); }).join(","); }); }
  function atualiza() {
    var all = (typeof state !== "undefined" && state && state.downloads) || [], run = all.filter(function (d) { return d.state === "running"; }), m = run[0], n = run.length, v = 0;
    run.forEach(function (d) { v += d.speed || 0; });
    P = m ? frac(m) : 0;
    var out = all.filter(function (d) { return d !== m; }).slice(0, 4); var i; if (window.CENA_ON) for (i = 0; i < 4; i++) CENA.outros[i] = P; /* the five follow the first download; the portraits follow each one's own */
    w.className = m ? "" : "vazio"; w.querySelector(".pct span").textContent = Math.floor(P * 100);
    w.querySelector(".nome").textContent = m ? (m.name || m.host) + (n > 1 ? "  +" + (n - 1) : "") : t("no_downloads").split(".")[0];
    var q = w.querySelectorAll(".mais"); q[0].textContent = m ? fmtBytes(v) + "/s \u00b7 " + t("left").toLowerCase() + " " + curto(Math.floor(m.eta)) : ""; q[1].textContent = m && m.size > 0 ? fmtBytes(m.done) + " " + t("of", { done: "", size: fmtBytes(m.size) }).trim() : "";
    var c = cor(P); R.setProperty("--a", c[0]); R.setProperty("--b", c[1]);
    if (retr) { var fs = [0, 1, 2, 3, 4].map(function (i) { return all[i] ? frac(all[i]) : 0; }), key = fs.map(function (f) { return f >= .5 ? 1 : 0; }).join(""); if (key !== prev) { prev = key; for (i = 0; i < 5; i++) R.setProperty("--r" + (i + 1), "url(" + retr[i][fs[i] >= .5 ? 1 : 0] + ")"); } }
  }
  window.ATUALIZA = atualiza; setInterval(atualiza, 500); setTimeout(atualiza, 150);
  var calmo = matchMedia("(prefers-reduced-motion: reduce)").matches, fone = matchMedia("(max-width: 640px)");
  /* the scene is a file of the app: without it (the background service's page) the theme goes on, still */
  var s = document.createElement("script"); s.src = "/cena/anime.js"; document.body.appendChild(s);
  s.onload = function () { window.CENA_ON = 1; CENA.abre(function (desenha, retratos) {
    retr = retratos; atualiza(); var ctx = { canvas: cena.firstChild }, ult = 0, T = 2, visivel = true;
    new IntersectionObserver(function (e) { visivel = e[0].isIntersecting; }).observe(cena);
    function f(n) { if (!calmo) requestAnimationFrame(f); if (ult && (!visivel || document.hidden)) { ult = n; return; } var d = ult ? Math.min(60, n - ult) : 16; ult = n; T += d / 1e3; window.SEM_LADO = fone.matches; desenha(ctx, P, T); }
    f(performance.now()); cena.className = "pronta"; window.CENA_PRONTA = 1;
  }); };
})();

/* Fire on the menus: one small WebGL canvas behind the header. Only the tab in use is made of fire; the others are charcoal and light up under the mouse. */
(function () {
  var H = document.querySelector("header"), nav = H.querySelector("nav"), c = document.createElement("canvas"); c.id = "fogo"; c.setAttribute("aria-hidden", "true");
  var gl = c.getContext("webgl", { alpha: true, antialias: false, depth: false, preserveDrawingBuffer: !!window.PARADO }); if (!gl) return;
  var FS = `precision highp float;uniform vec2 R;uniform float D,T,K,A;uniform vec4 B[7];uniform vec2 F[7];
float h(vec2 p){p=fract(p*vec2(123.34,345.45));p+=dot(p,p+34.345);return fract(p.x*p.y);}
float n(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*f*(f*(f*6.-15.)+10.);return mix(mix(h(i),h(i+vec2(1,0)),f.x),mix(h(i+vec2(0,1)),h(i+vec2(1,1)),f.x),f.y);}
float fb(vec2 p){return n(p)*.52+n(p*2.03+7.1)*.28+n(p*4.1+3.7)*.14+n(p*8.3+1.3)*.06;}
float cx(vec2 p,vec2 b,float r){vec2 q=abs(p)-b+r;return length(max(q,0.))+min(max(q.x,q.y),0.)-r;}
vec3 cor(float f){return f<.33?mix(vec3(.55,.05,.0),vec3(1.,.27,.02),f*3.):f<.7?mix(vec3(1.,.27,.02),vec3(1.,.72,.16),(f-.33)*2.7):mix(vec3(1.,.72,.16),vec3(1.,.97,.78),(f-.7)*3.3);}
void main(){vec2 p=vec2(gl_FragCoord.x,R.y-gl_FragCoord.y)/D;
 float w=fb(vec2(p.x/46.,p.y/60.+T*.9)),m=fb(vec2(p.x/15.+(w-.5)*2.6,p.y/25.+T*2.3)),s=n(vec2(p.x/34.+9.,T*.8));
 vec4 o=vec4(0);
 for(int i=0;i<7;i++){vec4 b=B[i];if(b.z<1.)continue;float q=F[i].x,g=F[i].y;vec2 v=p-b.xy;v.x+=K*v.y;
  float d=cx(v,b.zw,9.),y=v.y/b.w,up=-v.y-b.w+13.,alt=(17.+36.*q)*(.4+1.2*s)*A;
  /* the button: charcoal, warm where the fire touches it. The one in use is an ember: dark in the middle, glowing to the edge */
  float in_=smoothstep(1.,-1.,d);
  if(in_>0.&&(i==0||i>3)){vec3 k=mix(vec3(.15,.055,.05),vec3(.055,.022,.035),smoothstep(-1.,.7,y));o=mix(o,vec4(k,1.),in_*.8);}
  if(in_>0.){float e=fb(vec2(v.x/26.+(w-.5)*1.6,v.y/20.+T*.9)),c=exp(min(d,0.)/mix(5.,10.,q))*(.35+1.1*e)+smoothstep(-.1,-1.25,y)*(.2+.75*m)*.8;
   float u=g*.62+q*.2;vec3 br=mix(vec3(.30,.06,.02),vec3(.80,.25,.03),smoothstep(.3,.75,e));o=mix(o,vec4(br,1.),in_*clamp(u,0.,.84));
   float ca=clamp(c*.96*q,0.,.95);o=mix(o,vec4(cor(clamp(.16+c*.62,0.,.86)),1.),in_*ca);}
  /* tongues: born inside the button, without a line, thinner as they climb, swaying */
  float x=abs(v.x+(w-.5)*max(up,0.)*1.5),lado=smoothstep(b.z+2.,b.z-12.,x+max(up-9.,0.)*.34);
  float l=up>0.?lado*clamp(1.-up/(alt*(.15+1.5*m)),0.,1.)*smoothstep(0.,13.,up):0.;l=pow(l,.85)*smoothstep(.0,.25,q)*smoothstep(0.,12.,p.y);
  /* light on the air around, no outline */
  float z=exp(-max(d,0.)/(6.+10.*q))*(.10+.34*m)*q*(1.-in_);
  float f=clamp(l*1.12,0.,.93),al=clamp(smoothstep(.0,.42,f)*.97+z*.75,0.,1.);
  o=mix(o,vec4(mix(vec3(1.,.34,.04),cor(f),smoothstep(.02,.25,f)),1.),al);
  /* sparks */
  if(q>.4)for(int j=0;j<7;j++){float J=float(j),V=T*(.42+.05*J)+J*.37,u=fract(V),r=h(vec2(J,floor(V)));vec2 e=v-vec2((r*2.-1.)*b.z*.9+sin(u*7.+J*2.)*7.,-b.w-u*52.);float yy=smoothstep(1.9,.3,length(e))*(1.-u)*q;o=mix(o,vec4(1.,.86,.45,1.),yy);}
 }
 gl_FragColor=vec4(o.rgb*o.a,o.a);}`;
  function sh(t, s) { var x = gl.createShader(t); gl.shaderSource(x, s); gl.compileShader(x); if (!gl.getShaderParameter(x, gl.COMPILE_STATUS)) throw new Error("fogo " + gl.getShaderInfoLog(x)); return x; }
  var P = gl.createProgram(); gl.attachShader(P, sh(gl.VERTEX_SHADER, "attribute vec2 a;void main(){gl_Position=vec4(a,0,1);}")); gl.attachShader(P, sh(gl.FRAGMENT_SHADER, FS)); gl.linkProgram(P); gl.useProgram(P);
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer()); gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW); gl.enableVertexAttribArray(0); gl.bindAttribLocation(P, 0, "a"); gl.linkProgram(P); gl.useProgram(P); gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
  var U = {}; ["R", "D", "T", "K", "A", "B", "F"].forEach(function (k) { U[k] = gl.getUniformLocation(P, k); });
  H.insertBefore(c, H.firstChild); document.documentElement.classList.add("fogo");
  var tabs = [].slice.call(nav.querySelectorAll("button")), ex = [document.getElementById("themes"), document.getElementById("lang")], alvo = [], K = 0, D = 1, sel = null, q = [0, 0, 0, 0, 0, 0, 0], B = new Float32Array(28), F = new Float32Array(14), quente = null, vis = true;
  [].concat(tabs, ex).forEach(function (b) { b.addEventListener("pointerenter", function (e) { if (e.pointerType !== "touch") quente = b; }); b.addEventListener("pointerleave", function () { if (quente === b) quente = null; }); });
  function caixa(b) { var h = H.getBoundingClientRect(), r = b.getBoundingClientRect(); return [(r.left + r.right) / 2 - h.left, (r.top + r.bottom) / 2 - h.top, b.offsetWidth / 2, b.offsetHeight / 2]; }
  function mede() {
    var w = H.clientWidth, h = H.clientHeight + 24; D = Math.min(2, window.devicePixelRatio || 1); if (c.width !== Math.round(w * D) || c.height !== Math.round(h * D)) { c.width = Math.round(w * D); c.height = Math.round(h * D); c.style.height = h + "px"; }
    K = getComputedStyle(nav).transform === "none" ? 0 : Math.tan(Math.PI / 20); alvo = [caixa(nav)].concat(tabs.slice(0, 3).map(caixa), ex.map(caixa));
  }
  function quadro(t, dt) {
    var s = -1; tabs.forEach(function (b, i) { if (b.classList.contains("sel")) s = i; }); var e = 1 - Math.exp(-dt * 11), g = 1 - Math.exp(-dt * 7);
    /* 0 bar, 1-3 tabs, 4-5 Themes and language, 6 the tab in use, which travels from one to the other */
    for (var i = 0; i < 6; i++) { var b = i ? [].concat(tabs.slice(0, 3), ex)[i - 1] : null, v = !i ? 0 : b === quente && i - 1 !== s ? .62 : 0; q[i] += (v - q[i]) * g; B.set(alvo[i], i * 4); if (i > 0 && i < 4 && q[i] < .02) B[i * 4 + 2] = 0; F[i * 2] = q[i]; }
    if (s >= 0) { var a = alvo[s + 1]; sel = sel ? sel.map(function (x, k) { return x + (a[k] - x) * e; }) : a.slice(); B.set(sel, 24); F[12] = 1; F[13] = 1; } else B[26] = 0;
    gl.viewport(0, 0, c.width, c.height); gl.uniform2f(U.R, c.width, c.height); gl.uniform1f(U.D, D); gl.uniform1f(U.T, t); gl.uniform1f(U.K, K); gl.uniform1f(U.A, K ? 1 : .6); gl.uniform4fv(U.B, B); gl.uniform2fv(U.F, F); gl.drawArrays(gl.TRIANGLES, 0, 3);
  }
  new IntersectionObserver(function (e) { vis = e[0].isIntersecting; }).observe(H); addEventListener("resize", mede); setInterval(mede, 300); mede();
  if (document.fonts) document.fonts.ready.then(mede);
  if (window.PARADO || matchMedia("(prefers-reduced-motion: reduce)").matches) { if (window.QUENTE) quente = tabs[2]; setInterval(function () { sel = null; quadro(window.TF || 5.3, 9); }, 300); return; }
  var u = 0, T = 3; (function f(x) { requestAnimationFrame(f); var d = u ? Math.min(.05, (x - u) / 1e3) : .016; u = x; if (!vis || document.hidden) return; T += d; if (T > 900) T = 3; quadro(T, d); })(performance.now());
})();
