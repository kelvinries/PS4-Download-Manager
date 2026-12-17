#!/bin/sh
# DNS of the console build (own UDP client) on a PC: a fake DNS server answers files.test with 127.0.0.1,
# the app is built with -DPS4DM_OWN_DNS and downloads a file by that name.
#   sh tests/dns_e2e.sh
set -u
export PS4DM_NO_GUARD=1 # the page asks for the TV's code; these scripts call the API directly
T=$(mktemp -d); FAIL=0; SRV=; DNS=; APP=
trap 'kill $SRV $DNS $APP 2>/dev/null; rm -rf "$T"' EXIT
mkdir "$T/srv" "$T/home" "$T/b"
head -c 6000000 /dev/urandom > "$T/srv/f.bin"
WANT=$(sha256sum "$T/srv/f.bin" | cut -d' ' -f1)
cat > "$T/dns.py" <<'PY'
import socket, struct
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.bind(("127.0.0.1", 5353))
while True:
    q, a = s.recvfrom(512)
    i = 12; name = []
    while q[i]:
        n = q[i]; name.append(q[i+1:i+1+n].decode()); i += n + 1
    end = i + 5; nm = ".".join(name)
    if nm == "files.test":
        r = q[:2] + b"\x81\x80" + q[4:6] + b"\x00\x01\x00\x00\x00\x00" + q[12:end] + b"\xc0\x0c\x00\x01\x00\x01\x00\x00\x00\x3c\x00\x04\x7f\x00\x00\x01"
    else:
        r = q[:2] + b"\x81\x83" + q[4:6] + b"\x00\x00\x00\x00\x00\x00" + q[12:end]
    s.sendto(r, a)
PY
cat > "$T/srv.py" <<'PY'
import http.server, os, re, sys
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def do_GET(self):
        p = os.path.join(sys.argv[1], os.path.basename(self.path)); size = os.path.getsize(p)
        start, end = 0, size - 1
        m = re.match(r"bytes=(\d+)-(\d*)", self.headers.get("Range") or "")
        if m:
            start = int(m.group(1)); end = int(m.group(2)) if m.group(2) else size - 1
            self.send_response(206); self.send_header("Content-Range", "bytes %d-%d/%d" % (start, end, size))
        else: self.send_response(200)
        self.send_header("Accept-Ranges", "bytes"); self.send_header("Content-Length", str(end - start + 1)); self.end_headers()
        with open(p, "rb") as f:
            f.seek(start); left = end - start + 1
            while left > 0:
                b = f.read(min(65536, left))
                if not b: break
                try: self.wfile.write(b)
                except Exception: return
                left -= len(b)
http.server.ThreadingHTTPServer(("127.0.0.1", 9913), H).serve_forever()
PY
python3 -I "$T/dns.py" & DNS=$!
python3 -I "$T/srv.py" "$T/srv" >/dev/null 2>&1 & SRV=$!
make -s build/host/gen/web_index.h >/dev/null 2>&1
clang -std=c11 -O1 -Isrc -Ibuild/host/gen -D_DEFAULT_SOURCE -DPS4DM_OWN_DNS -Wno-format-truncation \
  src/util.c src/log.c src/json.c src/ui_text.c src/http.c src/dns.c src/probe.c src/zipx.c src/extract.c src/fs.c src/history.c src/exhistory.c src/settings.c src/resolve.c src/torbox.c src/dl.c src/stubs.c src/web.c src/main.c -lpthread -o "$T/b/app" || { echo "build FAILED"; exit 1; }
PS4DM_DNS=127.0.0.1:5353 PS4DM_HOME="$T/home" "$T/b/app" >"$T/app.log" 2>&1 & APP=$!
sleep 2
curl -s -X POST http://127.0.0.1:8130/api/downloads -H 'Content-Type: application/json' -d "{\"url\":\"http://files.test:9913/f.bin\",\"dir\":\"$T/home\",\"connections\":4}" >/dev/null
sleep 4
GOT=$(sha256sum "$T/home/f.bin" 2>/dev/null | cut -d' ' -f1)
if [ "$GOT" = "$WANT" ]; then echo "1) name resolved by the own DNS client, file equal: OK"; else echo "1) FAIL (checksum)"; FAIL=1; tail -5 "$T/app.log"; fi
curl -s -X POST http://127.0.0.1:8130/api/downloads -H 'Content-Type: application/json' -d "{\"url\":\"http://nao-existe.test:9913/f.bin\",\"dir\":\"$T/home\",\"name\":\"x.bin\"}" >/dev/null
sleep 2
if curl -s http://127.0.0.1:8130/api/state | grep -q "name not found"; then echo "2) unknown name refused (name not found): OK"; else echo "2) FAIL"; FAIL=1; fi
[ $FAIL = 0 ] && echo "dns_e2e: all good" || echo "dns_e2e: FAILED"
exit $FAIL
