#!/usr/bin/env python3
"""grava.py <output folder> <job>...: records the Anime theme's scene, 1920x1080 at 30 pictures a second, for src/filme.c (Edge on Windows draws, build/filme_pack packs).
Jobs: "n05" the loop for 5% (90 pictures; the last ones melt into the first), "pt", "en", "tr" the 6 s intro in that language. N: fewer pictures, for a try."""
import http.server, json, os, re, subprocess, sys, threading, time, base64
H = os.path.dirname(os.path.abspath(__file__)); M = H + "/../maquetes-tv"; OUT = os.path.abspath(sys.argv[1]); JOBS = sys.argv[2:]; os.makedirs(OUT, exist_ok=True)
N = int(os.environ.get("N", "0"))
EDGE = "/mnt/c/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"
subprocess.run([sys.executable, M + "/anime-novo/gera.py", OUT], check=True) # an-intro.html: the scene and the intro in one page
h = open(OUT + "/an-intro.html", encoding="utf-8").read()
def t(a, b):
    global h
    assert h.count(a) == 1, (h.count(a), a[:80]); h = h.replace(a, b)
t("/*PRE*/", "window.PARADO=true;window.FIXT=.001;")
t("gl.uniform1f(F.u.T,t)", "gl.uniform1f(F.u.T,window.CEUT?CEUT(t):t)")
TX = {"pt": ["Baixe direto no console, pelo celular ou PC", "Criado por <b>@KelvinRies_</b>"], "en": ["Download straight to your console, from your phone or PC", "Created by <b>@KelvinRies_</b>"],
      "tr": ["Telefonunuzdan veya PC'nizden doğrudan konsolunuza indirin", "<b>@KelvinRies_</b> tarafından oluşturuldu"]}
t("desenha(ctx, p, 2 + t);", "window.DES=desenha;window.CTX=ctx;desenha(ctx, p, 2 + t);")
REC = '''<script>const JOBS=%s,TX=%s,NN=%d;const W0=setInterval(()=>{if(window.CENA_PRONTA&&document.fonts.status=="loaded"){clearInterval(W0);grava().catch(e=>fetch("/erro",{method:"POST",body:String(e&&e.stack||e)}))}},100);
async function grava(){const gl=[...document.querySelectorAll("canvas")].pop(),o=document.createElement("canvas");o.width=1920;o.height=1080;const g=o.getContext("2d",{willReadFrequently:true,alpha:false});let esp=Promise.resolve();
const manda=async j=>{const d=g.getImageData(0,0,1920,1080).data;await esp;esp=fetch("/q?"+j,{method:"POST",body:d})};
for(const j of JOBS){if(j[0]=="n"){const p=+j.slice(1)/100,L=3,F=NN||90,X=20;window.SO=true;window.CEUT=()=>7; for(let i=0;i<F;i++){const t=40+i/30;g.globalAlpha=1;if(i<X){DES(CTX,p,t+L);g.drawImage(gl,0,0);const u=i/X;g.globalAlpha=u*u*(3-2*u)}DES(CTX,p,t);g.drawImage(gl,0,0);await manda(j)}}
else await filme(j,g,gl,manda);await esp;await fetch("/fim?"+j)}await fetch("/tudo")}</script>''' % (json.dumps(JOBS), json.dumps(TX), N)
REC += open(H + "/abertura.js.html", encoding="utf-8").read() if os.path.exists(H + "/abertura.js.html") else ""
h = h.replace("</html>", REC + "</html>")
pipe, done = {}, threading.Event()
class S(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def ok(self, b=b"ok", c="text/plain"):
        self.send_response(200); self.send_header("Content-Type", c); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        k = self.path.partition("?")[2]
        if self.path == "/": return self.ok(h.encode(), "text/html; charset=utf-8")
        if self.path.startswith("/fim"):
            p = pipe.pop(k); p.stdin.close(); p.wait(); print(k, round(time.time() - T0), "s", flush=True)
        if self.path.startswith("/tudo"): done.set()
        self.ok()
    def do_POST(self):
        k = self.path.partition("?")[2]; b = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path.startswith("/erro"): print("ERRO", b.decode()); done.set(); return self.ok()
        if k not in pipe:
            pipe[k] = subprocess.Popen([H + "/../../../build/filme_pack", "clip", f"{OUT}/{k}.clip", "30" if k[0] == "n" else "15"], stdin=subprocess.PIPE)
        pipe[k].stdin.write(b); self.ok()
T0 = time.time(); PORT = int(os.environ.get("PORT", "8151"))
srv = http.server.ThreadingHTTPServer(("127.0.0.1", PORT), S); threading.Thread(target=srv.serve_forever, daemon=True).start()
e = subprocess.Popen([EDGE, "--headless", "--no-first-run", "--enable-gpu", "--use-angle=d3d11", "--remote-debugging-port=0", f"--user-data-dir=C:\\Users\\Kelvin\\AppData\\Local\\Temp\\ps4dm-pr-rec{PORT}", "--window-size=1920,1080", f"http://localhost:{PORT}/"], cwd="/mnt/c", stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
ok = done.wait(float(os.environ.get("LIMITE", "3000")))
subprocess.run(["powershell.exe", "-NoProfile", "-Command", f"Get-CimInstance Win32_Process -Filter \"Name='msedge.exe'\" | Where-Object {{ $_.CommandLine -match 'ps4dm-pr-rec{PORT}' }} | ForEach-Object {{ Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }}"], cwd="/mnt/c", stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
print("fim" if ok else "TEMPO ESGOTADO", round(time.time() - T0), "s")
