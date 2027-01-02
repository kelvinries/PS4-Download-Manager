#!/bin/sh
# Sending files from the PC to the console through the page: PUT /api/upload, streamed to the drive.
#   sh tests/upload_e2e.sh build/host/ps4dm_host
set -u
BIN=${1:-build/host/ps4dm_host}
T=$(mktemp -d); FAIL=0; APP=
trap 'kill $APP 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/home/dest"
head -c 300000000 /dev/urandom > "$T/big.bin"
WANT=$(sha256sum "$T/big.bin" | cut -d' ' -f1)
want() { if [ "$2" = "$3" ]; then echo "  ok: $1"; else echo "  FAIL: $1 (got '$2', wanted '$3')"; FAIL=1; fi; }
field() { python3 -I -c "import sys,json; d=json.load(sys.stdin); print($1)"; }
U=http://127.0.0.1:8130
D="$T/home/dest"
enc() { python3 -I -c "import sys,urllib.parse as u; print(u.quote(sys.argv[1], safe=''))" "$1"; }
put() { curl -s -T "$1" "$U/api/upload?dir=$(enc "$2")&name=$(enc "$3")"; }

PS4DM_NO_GUARD=1 PS4DM_HOME="$T/home" "$BIN" >"$T/app.log" 2>&1 & APP=$!; sleep 2
R=$(put "$T/big.bin" "$D" "big.bin"); want "300 MB goes in" "$(echo "$R" | field "d['ok']")" True
want "same bytes" "$(sha256sum "$D/big.bin" | cut -d' ' -f1)" "$WANT"
want "no .ps4dm-part left" "$(ls "$D" | grep -c part)" 0
R=$(put "$T/big.bin" "$D" "big.bin"); want "same name: the new one is renamed" "$(echo "$R" | field "d['name']")" "big (1).bin"
echo hello > "$T/n.txt"
R=$(put "$T/n.txt" "$D" "foto ação 1.txt"); want "spaces and accents" "$(echo "$R" | field "d['name']")" "foto ação 1.txt"
want "that file is there" "$(cat "$D/foto ação 1.txt")" hello
want "name with a slash is refused" "$(put "$T/n.txt" "$D" "../x.txt" | field "d['ok']")" False
want "hidden name is refused" "$(put "$T/n.txt" "$D" ".x" | field "d['ok']")" False
want "missing folder is refused" "$(put "$T/n.txt" "$T/home/nope" "a.txt" | field "d['ok']")" False
want "outside the roots is refused" "$(put "$T/n.txt" "/etc" "a.txt" | field "d['ok']")" False
want "nothing outside" "$(test -e "$T/home/x.txt" && echo found || echo none)" none
: > "$T/empty"; want "an empty file" "$(put "$T/empty" "$D" "empty.bin" | field "d['ok']")" True

# stops halfway: the file must not appear
python3 -I - "$T" <<'PY'
import socket, sys, urllib.parse as u
T = sys.argv[1]
s = socket.create_connection(("127.0.0.1", 8130))
q = "dir=%s&name=half.bin" % u.quote(T + "/home/dest")
s.sendall(("PUT /api/upload?%s HTTP/1.1\r\nHost: 127.0.0.1:8130\r\nContent-Length: 10000000\r\n\r\n" % q).encode() + b"x" * 1000000)
s.close()
PY
sleep 1.5
want "half an upload leaves no file" "$(ls "$D" | grep -c half)" 0
# two uploads stuck: a third is turned away
python3 -I - "$T" > "$T/third.txt" <<'PY'
import socket, sys, time, urllib.parse as u, urllib.request as r
T = sys.argv[1]; socks = []
for n in ("s1", "s2"):
    s = socket.create_connection(("127.0.0.1", 8130))
    s.sendall(("PUT /api/upload?dir=%s&name=%s.bin HTTP/1.1\r\nHost: 127.0.0.1:8130\r\nContent-Length: 5000000\r\n\r\nabc" % (u.quote(T + "/home/dest"), n)).encode())
    socks.append(s)
time.sleep(1)
try:
    req = r.Request("http://127.0.0.1:8130/api/upload?dir=%s&name=s3.bin" % u.quote(T + "/home/dest"), data=b"abc", method="PUT")
    r.urlopen(req); print("accepted")
except Exception as e:
    print(getattr(e, "code", e))
for s in socks: s.close()
PY
want "a third at once gets 429" "$(cat "$T/third.txt")" 429
sleep 1
want "after they end, a new one is taken" "$(put "$T/n.txt" "$D" "again.txt" | field "d['ok']")" True
kill $APP; sleep 0.5

# with the code on, the upload needs it too
echo '{"guard":true,"guard_v":2}' > "$T/home/ps4dm/settings.json" # off by default since 0.0.159
PS4DM_TEST_PIN=4321 PS4DM_HOME="$T/home" "$BIN" >"$T/app.log" 2>&1 & APP=$!; sleep 2
want "without the code: 401" "$(curl -s -o /dev/null -w '%{http_code}' -T "$T/n.txt" "$U/api/upload?dir=$D&name=c.txt")" 401
want "with the code: taken" "$(curl -s -u :4321 -T "$T/n.txt" "$U/api/upload?dir=$D&name=c.txt" | field "d['ok']")" True
[ $FAIL = 0 ] && echo "upload_e2e: all passed" || { echo "upload_e2e: FAILED"; tail -15 "$T/app.log"; }
exit $FAIL
