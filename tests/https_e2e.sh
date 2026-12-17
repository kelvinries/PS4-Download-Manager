#!/bin/sh
# End-to-end HTTPS check: starts a local TLS server with a self-signed certificate, runs the app, and
# downloads a 20 MB file with 8 connections. Needs python3 and the openssl command.
#   sh tests/https_e2e.sh build/host/ps4dm_host
set -u
export PS4DM_NO_GUARD=1 # the page asks for the TV's code; these scripts call the API directly
BIN=${1:-build/host/ps4dm_host}
T=$(mktemp -d)
FAIL=0
trap 'kill $SRV $APP 2>/dev/null; rm -rf "$T"' EXIT
openssl req -x509 -newkey ${KEYSPEC:-rsa:2048} -nodes -keyout "$T/k.pem" -out "$T/c.pem" -days 2 -subj "/CN=localhost" -addext "subjectAltName=DNS:localhost" >/dev/null 2>&1 || { echo "openssl command missing"; exit 2; }
mkdir "$T/srv" "$T/home"
head -c 20000000 /dev/urandom > "$T/srv/teste.bin"
WANT=$(sha256sum "$T/srv/teste.bin" | cut -d' ' -f1)
cat > "$T/srv.py" <<'PY'
import http.server, os, re, ssl, sys
ROOT, CERT, KEY, PORT = sys.argv[1:5]
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    def log_message(self, *a): pass
    def do_GET(self):
        p = os.path.join(ROOT, os.path.basename(self.path)); size = os.path.getsize(p)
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
srv = http.server.ThreadingHTTPServer(("127.0.0.1", int(PORT)), H)
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(CERT, KEY)
srv.socket = ctx.wrap_socket(srv.socket, server_side=True); srv.serve_forever()
PY
python3 -I "$T/srv.py" "$T/srv" "$T/c.pem" "$T/k.pem" 9912 >/dev/null 2>&1 & SRV=$!
# a second server: a certificate for "localhost" signed by a test CA (the CA is given to the app as one more root)
openssl req -x509 -newkey rsa:2048 -nodes -keyout "$T/ca.key" -out "$T/ca.pem" -days 2 -subj "/CN=Test CA" -addext "basicConstraints=critical,CA:TRUE" >/dev/null 2>&1
openssl req -newkey ${KEYSPEC:-rsa:2048} -nodes -keyout "$T/l.key" -out "$T/l.csr" -subj "/CN=localhost" >/dev/null 2>&1
printf 'subjectAltName=DNS:localhost\nbasicConstraints=CA:FALSE\n' > "$T/l.ext"
openssl x509 -req -in "$T/l.csr" -CA "$T/ca.pem" -CAkey "$T/ca.key" -CAcreateserial -out "$T/l.pem" -days 2 -extfile "$T/l.ext" >/dev/null 2>&1
cat "$T/l.pem" "$T/ca.pem" > "$T/chain.pem"
python3 -I "$T/srv.py" "$T/srv" "$T/chain.pem" "$T/l.key" 9913 >/dev/null 2>&1 & SRV2=$!
trap 'kill $SRV $SRV2 $APP 2>/dev/null; rm -rf "$T"' EXIT
PS4DM_EXTRA_ROOTS="$T/ca.pem" PS4DM_HOME="$T/home" "$BIN" >"$T/app.log" 2>&1 & APP=$!
sleep 2
post() { curl -s -X POST http://127.0.0.1:8130/api/downloads -H 'Content-Type: application/json' -d "$1" >/dev/null; }
state() { curl -s http://127.0.0.1:8130/api/state | python3 -I -c "import sys,json; d=json.load(sys.stdin)['downloads']; x=[i for i in d if i['id']==$1][0]; print(x['state'], x.get('error',''))"; }

post "{\"url\":\"https://127.0.0.1:9912/teste.bin\",\"dir\":\"$T/home\",\"connections\":8,\"insecure\":true}"
sleep 5
echo "1) certificate not checked (the page's default): $(state 1)"
GOT=$(sha256sum "$T/home/teste.bin" 2>/dev/null | cut -d' ' -f1)
if [ "$GOT" = "$WANT" ]; then echo "   checksum equal: OK"; else echo "   checksum DIFFERENT: FAIL"; FAIL=1; fi

post "{\"url\":\"https://127.0.0.1:9912/teste.bin\",\"dir\":\"$T/home\",\"name\":\"verificado.bin\",\"connections\":2,\"insecure\":false}"
sleep 3
R=$(state 2); echo "2) certificate checked, self-signed server: $R"
case "$R" in
    *done*) echo "   should have been refused: FAIL"; FAIL=1 ;; *"not trusted"*|*failed*) echo "   refused: OK" ;; *) echo "   should have been refused: FAIL"; FAIL=1 ;; esac
if [ "${OWN_TLS:-0}" = 1 ]; then
    post "{\"url\":\"https://localhost:9912/teste.bin\",\"dir\":\"$T/home\",\"name\":\"auto.bin\",\"connections\":2,\"insecure\":false}"
    sleep 3
    R=$(state 3); echo "2b) self-signed certificate for the right name, not from a trusted CA: $R"
    case "$R" in *"trusted root"*) echo "   refused for the right reason: OK" ;; *) echo "   wrong answer: FAIL"; FAIL=1 ;; esac
    post "{\"url\":\"https://localhost:9913/teste.bin\",\"dir\":\"$T/home\",\"name\":\"ca.bin\",\"connections\":4,\"insecure\":false}"
    sleep 5
    R=$(state 4); echo "3) certificate checked, signed by a trusted CA, name matches: $R"
    GOT=$(sha256sum "$T/home/ca.bin" 2>/dev/null | cut -d' ' -f1)
    if [ "$GOT" = "$WANT" ]; then echo "   checksum equal: OK"; else echo "   checksum DIFFERENT: FAIL"; FAIL=1; fi
    post "{\"url\":\"https://127.0.0.1:9913/teste.bin\",\"dir\":\"$T/home\",\"name\":\"nome.bin\",\"connections\":2,\"insecure\":false}"
    sleep 3
    R=$(state 5); echo "4) the certificate is for localhost, the link says 127.0.0.1: $R"
    case "$R" in *done*) echo "   should have been refused: FAIL"; FAIL=1 ;; *) echo "   refused: OK" ;; esac
    grep -q "tls: certificate of localhost: valid" "$T/app.log" && echo "   the log says the certificate is valid: OK" || { echo "   no 'valid' line in the log: FAIL"; FAIL=1; }
fi
[ $FAIL = 0 ] && echo "https_e2e: all good" || echo "https_e2e: FAILED"
exit $FAIL
