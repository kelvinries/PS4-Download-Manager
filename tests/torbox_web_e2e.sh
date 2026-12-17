#!/bin/sh
# "Use TorBox" for a site's link, end to end against a fake TorBox API: the link goes to /webdl/createwebdownload, the app waits
# for the download to be ready, asks /webdl/requestdl for the file's link and downloads it.
#   sh tests/torbox_web_e2e.sh build/host/ps4dm_host
set -u
export PS4DM_NO_GUARD=1
BIN=${1:-build/host/ps4dm_host}
T=$(mktemp -d); FAIL=0; APP=; SRV=
trap 'kill $APP $SRV 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/home" "$T/srv"
head -c 3000000 /dev/urandom > "$T/srv/game.bin"
WANT=$(sha256sum "$T/srv/game.bin" | cut -d' ' -f1)
cat > "$T/fake.py" <<'PY'
import http.server, json, sys, os
ROOT, PORT = sys.argv[1], int(sys.argv[2])
polls = {"n": 0}
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"
    def log_message(self, *a): pass
    def send_json(self, obj):
        b = json.dumps(obj).encode(); self.send_response(200); self.send_header("Content-Type", "application/json"); self.send_header("Content-Length", str(len(b))); self.end_headers(); self.wfile.write(b)
    def do_POST(self):
        n = int(self.headers.get("Content-Length") or 0); body = self.rfile.read(n).decode()
        if self.path.startswith("/v1/api/webdl/createwebdownload") and "http://127.0.0.1" in body:
            self.send_json({"success": True, "error": None, "detail": "ok", "data": {"hash": "h1", "webdownload_id": 55}})
        else: self.send_json({"success": False, "error": "BAD", "detail": "no"})
    def do_GET(self):
        p = self.path
        if p.startswith("/v1/api/user/me"): self.send_json({"success": True, "data": {"plan": 1}})
        elif p.startswith("/v1/api/webdl/mylist"):
            polls["n"] += 1
            done = polls["n"] > 2
            self.send_json({"success": True, "data": {"id": 55, "hash": "h1", "name": "game.bin", "download_state": "completed" if done else "downloading", "progress": 1 if done else 0.4,
                "size": 3000000, "download_finished": done, "download_present": done,
                "files": [{"id": 0, "name": "game.bin", "short_name": "game.bin", "size": 3000000}] if done else None}})
        elif p.startswith("/v1/api/webdl/requestdl"):
            self.send_json({"success": True, "data": "http://127.0.0.1:%d/file/game.bin" % PORT})
        elif p.startswith("/file/"):
            data = open(os.path.join(ROOT, "game.bin"), "rb").read()
            self.send_response(200); self.send_header("Content-Length", str(len(data))); self.end_headers(); self.wfile.write(data)
        else: self.send_response(404); self.end_headers()
http.server.ThreadingHTTPServer(("127.0.0.1", PORT), H).serve_forever()
PY
python3 -I "$T/fake.py" "$T/srv" 9941 >/dev/null 2>&1 & SRV=$!
PS4DM_TORBOX=http://127.0.0.1:9941/v1/api PS4DM_HOME="$T/home" "$BIN" >"$T/app.log" 2>&1 & APP=$!
sleep 2
U=http://127.0.0.1:8130; J='Content-Type: application/json'
want() { if [ "$2" = "$3" ]; then echo "  ok: $1"; else echo "  FAIL: $1 (got '$2', wanted '$3')"; FAIL=1; fi; }
want "key accepted" "$(curl -s -X POST $U/api/torbox/key -H "$J" -d '{"key":"0123456789abcdef0123456789abcdef"}' | python3 -I -c "import sys,json; print(json.load(sys.stdin)['ok'])")" True
want "a site's link is taken" "$(curl -s -X POST $U/api/torbox -H "$J" -d "{\"link\":\"http://127.0.0.1:9941/page/abc\",\"dir\":\"$T/home\",\"connections\":2}" | python3 -I -c "import sys,json; print(json.load(sys.stdin)['ok'])")" True
sleep 14
want "the file arrived" "$(sha256sum "$T/home/game.bin" 2>/dev/null | cut -d' ' -f1)" "$WANT"
want "a link that is not http is refused" "$(curl -s -o /dev/null -w '%{http_code}' -X POST $U/api/torbox -H "$J" -d "{\"link\":\"ftp://x/y\",\"dir\":\"$T/home\"}")" 409
[ $FAIL = 0 ] && echo "torbox_web_e2e: all passed" || { echo "torbox_web_e2e: FAILED"; tail -25 "$T/app.log"; }
exit $FAIL
