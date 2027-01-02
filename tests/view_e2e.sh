#!/bin/sh
# Following the downloads with the app frozen or closed (src/view.c), with the real app and the service's own code.
#   sh tests/view_e2e.sh build/host/ps4dm_host build/host/view_host
set -u
export PS4DM_TEST_PIN=4321
BIN=$1; SVC=$2; T=$(mktemp -d); FAIL=0; APP=; D=; W=
trap 'kill -CONT $APP 2>/dev/null; kill $APP $D $W 2>/dev/null; sleep .3; rm -rf "$T"' EXIT
S=$T/home/ps4dm; mkdir -p "$S" "$T/www"; echo ruby > "$S/theme.txt"
head -c 60000000 /dev/urandom > "$T/www/jogo.pkg"
A=http://127.0.0.1:8130; V=http://127.0.0.1:8132; J='Content-Type: application/json'
want() { if [ "$2" = "$3" ]; then echo "  ok: $1"; else echo "  FAIL: $1 (got '$2', wanted '$3')"; FAIL=1; fi; }
code() { curl -s -m 5 -o /dev/null -w '%{http_code}' "$@"; }
get() { python3 -I -c "import sys,json; d=json.load(sys.stdin); print($1)" 2>/dev/null; }
until_ok() { i=0; while [ $i -lt 40 ]; do curl -s -m 1 -o /dev/null "$1" && return; sleep .25; i=$((i+1)); done; echo "  FAIL: no answer from $1"; FAIL=1; }
python3 -I - "$T/www" <<'P' & W=$!
import http.server, os, sys
root = sys.argv[1]
class H(http.server.BaseHTTPRequestHandler):
    def do_HEAD(self): self.do_GET(True)
    def do_GET(self, head=False):
        p = os.path.join(root, os.path.basename(self.path)); n = os.path.getsize(p); a, b = 0, n - 1
        r = self.headers.get("Range")
        if r: x, y = r[6:].split("-"); a = int(x); b = int(y) if y else b
        self.send_response(206 if r else 200)
        if r: self.send_header("Content-Range", f"bytes {a}-{b}/{n}")
        self.send_header("Accept-Ranges", "bytes"); self.send_header("Content-Length", str(b - a + 1)); self.end_headers()
        if not head:
            with open(p, "rb") as f:
                f.seek(a)
                try: self.wfile.write(f.read(b - a + 1))
                except OSError: pass
    def log_message(self, *a): pass
http.server.ThreadingHTTPServer(("127.0.0.1", 9931), H).serve_forever()
P
echo '{"guard":true,"guard_v":2}' > "$S/settings.json" # with the code turned on: what is checked below
"$SVC" "$S" > "$T/svc.log" 2>&1 & D=$!
until_ok $V/ping
want "before the app ever ran, no code is good" "$(code -u :4321 $V/api/state)" 401
PS4DM_HOME="$T/home" "$BIN" > "$T/app.log" 2>&1 & APP=$!
until_ok $A/ping
KEY=$(curl -s -u :4321 $A/api/view | get "d['key']")
want "the app gives a key of 32 digits" "${#KEY}" 32
want "and only with the TV's code" "$(code $A/api/view)" 401
curl -s -o /dev/null -u :4321 -X POST $A/api/settings -H "$J" -d '{"limit":3000000}'
sleep 2
curl -s -o /dev/null -u :4321 -X POST $A/api/downloads -H "$J" -d "{\"url\":\"http://127.0.0.1:9931/jogo.pkg\",\"dir\":\"$T/home\",\"connections\":2}"
sleep 2
kill -STOP $APP
want "the app is frozen, as behind a game" "$(code -m 2 -u :4321 $A/api/state)" 000
s1=$(curl -s -u ":$KEY" $V/api/state | get "d['downloads'][0]['done']"); sleep 2
s2=$(curl -s -u ":$KEY" $V/api/state | get "d['downloads'][0]['done']")
want "the service shows the download moving ($s1, $s2)" "$([ "$s2" -gt "$s1" ] && echo yes)" yes
for f in saira saira-italic chakra-500 chakra-600 chakra-700 urbanist cormorant jost; do want "the service has the letters too: $f" "$(curl -s $V/fontes/$f.woff | cmp -s - web/fontes/$f.woff && echo same)" same; done
want "with its name, state, theme" "$(curl -s -u ":$KEY" $V/api/state | get "d['downloads'][0]['name'], d['downloads'][0]['state'], d['theme'], d['view']")" "jogo.pkg running ruby True"
want "the TV's code opens it too, and gives the key" "$(curl -s -u :4321 $V/api/state | get "d['view_key']")" "$KEY"
want "no TorBox key in it" "$(curl -s -u ":$KEY" $V/api/state | grep -c torbox_key)" 0
want "nothing without a code" "$(code $V/api/state) $(code $V/api/history)" "401 401"
want "the page is index.html with the theme" "$(curl -s $V/ > "$T/v.html"; python3 -I - "$T/v.html" web <<'P'
import sys
g = open(sys.argv[1], "rb").read(); r = lambda n: open(sys.argv[2] + "/" + n, "rb").read()
p = r("index.html"); a, b = p.index(b"</head>"), p.index(b"</body>")
print("yes" if g == p[:a] + b"<style>\n" + r("tema-rubi.css") + b"</style>\n" + p[a:b] + b"<script>\n" + r("tema-rubi.js") + b"</script>\n" + p[b:] else "no")
P
)" yes
want "it changes nothing" "$(code -u ":$KEY" -X POST $V/api/downloads -d '{}') $(code -u ":$KEY" -X DELETE $V/api/history)" "405 405"
want "the log is not served" "$(code -u ":$KEY" $V/api/log)" 404
want "the app's page may read it" "$(curl -s -D - -o /dev/null -u ":$KEY" -H "Origin: $A" $V/api/state | tr -d '\r' | sed -n 's/^Access-Control-Allow-Origin: //p')" "$A"
want "its browser's question is answered" "$(code -X OPTIONS -H "Origin: $A" -H 'Access-Control-Request-Headers: authorization' $V/api/state)" 200
want "another site may not" "$(code -u ":$KEY" -H 'Origin: http://evil.example' $V/api/state) $(code -u ":$KEY" -H 'Host: evil.example' $V/api/state)" "403 403"
# connections that say nothing do not stop the page
python3 -I -c "
import socket,time
c=[socket.create_connection(('127.0.0.1',8132)) for _ in range(2)]; time.sleep(4)" & I=$!
want "idle connections only delay it" "$(code -u ":$KEY" $V/api/state)" 200
wait $I
kill -CONT $APP; kill $APP; wait $APP 2>/dev/null
want "the app is closed" "$(code -m 2 $A/ping)" 000
want "the service goes on" "$(curl -s -u ":$KEY" $V/api/state | get "d['downloads'][0]['state'] in ('running','done')")" True
for c in 0001 0001 0001 0002 0003 0004; do code -u :$c $V/api/state >/dev/null; done
want "4 different wrong codes: the right one still works" "$(code -u :4321 $V/api/state)" 200
for c in 0001 0002 0003 0004 0005; do R=$(code -u :$c $V/api/state); done
want "5 different ones: no code for a while" "$R $(code -u :4321 $V/api/state)" "429 429"
want "but a saved key works" "$(code -u ":$KEY" $V/api/state)" 200
i=0; while [ $i -lt 40 ] && [ "$(curl -s -u ":$KEY" $V/api/state | get "d['downloads'][0]['state']")" != done ]; do sleep .5; i=$((i+1)); done
want "it shows the end" "$(curl -s -u ":$KEY" $V/api/state | get "d['downloads'][0]['state']") $(cmp "$T/www/jogo.pkg" "$T/home/jogo.pkg" && echo same)" "done same"
want "and the history" "$(curl -s -u ":$KEY" $V/api/history | get "d['history'][0]['name']")" jogo.pkg
PS4DM_TEST_PIN=8765 PS4DM_HOME="$T/home" "$BIN" > "$T/app2.log" 2>&1 & APP=$!
until_ok $A/ping
want "opened again: the same key, the new code" "$(curl -s -u :8765 $A/api/view | get "d['key']") $(get "d['code']" < "$S/view.json")" "$KEY 8765"
# another service takes over: the port goes from one to the other
kill $D; "$SVC" "$S" > "$T/svc2.log" 2>&1 & N=$!; wait $D 2>/dev/null; D=$N; sleep 3
want "a new service gets the port" "$(code -u ":$KEY" $V/api/state)" 200
[ $FAIL = 0 ] && echo "view_e2e: all passed" || { echo "view_e2e: FAILED"; tail -20 "$S/daemon.txt"; }
exit $FAIL
