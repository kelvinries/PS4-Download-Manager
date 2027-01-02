#!/bin/sh
# The TV's code end to end: the API asks for it (HTTP Basic, empty user name), the page itself and /ping stay open, a wrong
# code is refused, turning the guard off opens everything again.
#   sh tests/auth_e2e.sh build/host/ps4dm_host
set -u
BIN=${1:-build/host/ps4dm_host}
T=$(mktemp -d); FAIL=0; APP=
trap 'kill $APP 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/home"
PS4DM_TEST_PIN=4821 PS4DM_HOME="$T/home" "$BIN" >"$T/app.log" 2>&1 & APP=$!
sleep 2
U=http://127.0.0.1:8130
code() { curl -s -o /dev/null -w '%{http_code}' "$@"; }
want() { if [ "$2" = "$3" ]; then echo "  ok: $1"; else echo "  FAIL: $1 (got $2, wanted $3)"; FAIL=1; fi; }
want "the page itself loads (it holds nothing private)" "$(code $U/)" 200
want "by default the address is enough" "$(code $U/api/state)" 200
want "a code of an older version does no harm" "$(code -u :1234 $U/api/state)" 200
want "the browser extension without a code" "$(code -H 'Origin: chrome-extension://abcdefghijklmnop' $U/api/state)" 200
want "another site's page is refused without the code too" "$(code -H 'Origin: http://evil.example' $U/api/state)" 403
want "and so is a page with no origin of its own" "$(code -X POST -H 'Origin: null' -H 'Content-Type: application/json' -d '{"on":true}' $U/api/guard)" 403
want "and a name pointed at the PS4" "$(code -H 'Host: evil.example:8130' $U/api/state)" 403
want "turn the code on" "$(code -X POST $U/api/guard -H 'Content-Type: application/json' -d '{"on":true}')" 200
want "api asks for the code" "$(code $U/api/state)" 401
want "wrong code" "$(code -u :0000 $U/api/state)" 401
want "right code" "$(code -u :4821 $U/api/state)" 200
want "another site's page is refused even with the right code" "$(code -u :4821 -H 'Origin: http://evil.example' $U/api/state)" 403
want "the browser extension is let in with the right code" "$(code -u :4821 -H 'Origin: chrome-extension://abcdefghijklmnop' $U/api/state)" 200
want "the browser extension without the code is not" "$(code -H 'Origin: chrome-extension://abcdefghijklmnop' $U/api/state)" 401
want "ping stays open" "$(code $U/ping)" 200
curl -s -u :4821 $U/api/state | grep -q 4821 && { echo "  FAIL: state leaks the code"; FAIL=1; } || echo "  ok: state does not show the code"
for c in 1111 2222 3333 4444 5555; do code -u :$c $U/api/state >/dev/null; done
want "5 different wrong codes: the TV code is not the old one any more or still refuses" "$(code -u :9999 $U/api/state)" 401
want "turn the guard off" "$(code -u :4821 -X POST $U/api/guard -H 'Content-Type: application/json' -d '{"on":false}')" 200
want "open to everyone" "$(code $U/api/state)" 200
want "turn it on again" "$(code -X POST $U/api/guard -H 'Content-Type: application/json' -d '{"on":true}')" 200
want "asks again" "$(code $U/api/state)" 401
start() { kill $APP 2>/dev/null; wait $APP 2>/dev/null; PS4DM_TEST_PIN=4821 PS4DM_HOME="$T/home" "$BIN" >>"$T/app.log" 2>&1 & APP=$!; sleep 2; }
start; want "turned on by the person: kept after a restart" "$(code $U/api/state)" 401
F=$(find "$T/home" -name settings.json | head -1); sed -i 's/,"guard_v":2//' "$F"
start; want "an update from 0.16.61, where it was on for everyone: off" "$(code $U/api/state)" 200
[ $FAIL = 0 ] && echo "auth_e2e: all passed" || echo "auth_e2e: FAILED"
exit $FAIL
