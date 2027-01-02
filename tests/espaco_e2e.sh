#!/bin/sh
# The update's free space check, through the page: a "GitHub" on this PC with version 9.9.9 and a small drive to pretend.
#   sh tests/espaco_e2e.sh build/host/ps4dm_host
BIN=$1; T=$(mktemp -d); FAIL=0; APP=; SRV=
trap 'kill $APP $SRV 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/home" "$T/www"; head -c 400000000 /dev/zero > "$T/www/PS4DM-9.9.9.pkg"; SHA=$(sha256sum "$T/www/PS4DM-9.9.9.pkg" | cut -c1-64)
echo "{\"tag_name\":\"v9.9.9\",\"body\":\"x\",\"assets\":[{\"name\":\"PS4DM-9.9.9.pkg\",\"size\":400000000,\"digest\":\"sha256:$SHA\",\"browser_download_url\":\"http://127.0.0.1:8971/PS4DM-9.9.9.pkg\"}]}" > "$T/www/rel.json"
(cd "$T/www" && exec python3 -m http.server 8971 --bind 127.0.0.1 >/dev/null 2>&1) & SRV=$!
H="$T/home/ps4dm"; mkdir -p "$H"
echo "http://127.0.0.1:8971/rel.json" > "$H/update_source.txt"; echo 100 > "$H/teste-livre-app.txt"
PS4DM_NO_GUARD=1 PS4DM_HOME="$T/home" "$BIN" > "$T/app.log" 2>&1 & APP=$!
st() { curl -s http://127.0.0.1:8130/api/state | python3 -I -c 'import json,sys; u=json.load(sys.stdin)["update"]; print(u["state"],u.get("error",""))'; }
ok() { if [ "$1" = 1 ]; then echo "  $2: OK"; else echo "  FAIL: $2 ($3)"; FAIL=1; fi; }
for i in $(seq 20); do S=$(st 2>/dev/null); case "$S" in newer*) break;; esac; sleep 1; done
case "$S" in newer*) ok 1 "the new version is seen";; *) ok 0 "the new version is seen" "$S";; esac
R=$(curl -s -X POST -H 'Content-Type: application/json' -d '{}' http://127.0.0.1:8130/api/update/download); S=$(st)
case "$R" in *space*|*espa*) ok 1 "refused with the drive almost full";; *) ok 0 "refused with the drive almost full" "$R";; esac
case "$S" in error*space*|error*espa*) ok 1 "the reason is on the card: $S";; *) ok 0 "the reason is on the card" "$S";; esac
echo 5000 > "$H/teste-livre-app.txt"
press() { curl -s -o /dev/null -w '%{time_total}' -X POST -H 'Content-Type: application/json' -d '{}' http://127.0.0.1:8130/api/update/$1; }
W=$(press download); S=$(st)
case $W in 0.[0-4]*) true;; *) false;; esac && ok 1 "the button answers at once ($W s)" || ok 0 "the button answers at once" "$W s"
case "$S" in preparing*|downloading*) ok 1 "the card changes at once: $S";; *) ok 0 "the card changes at once" "$S";; esac
for i in $(seq 20); do S=$(st); case "$S" in ready*) break;; esac; sleep 1; done
case "$S" in ready*) ok 1 "with room again, the same button downloads it";; *) ok 0 "with room again" "$S"; tail -15 "$T/app.log";; esac
[ $FAIL = 0 ] && echo "espaco_e2e: all passed"; exit $FAIL
