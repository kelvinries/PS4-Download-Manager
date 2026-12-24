#!/bin/sh
# Queue with 2 at a time, the SHA-256 check, the trash, the time window, settings export/import.
#   sh tests/features_e2e.sh build/host/ps4dm_host
set -u
export PS4DM_NO_GUARD=1
BIN=${1:-build/host/ps4dm_host}
T=$(mktemp -d); FAIL=0; APP=; SRV=
trap 'kill $APP $SRV 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/home" "$T/srv"
for n in a b c; do head -c 6000000 /dev/urandom > "$T/srv/$n.bin"; done
GOOD=$(sha256sum "$T/srv/a.bin" | cut -d' ' -f1)
(cd "$T/srv" && python3 -I -m http.server 9921 --bind 127.0.0.1 >/dev/null 2>&1) & SRV=$!
PS4DM_HOME="$T/home" "$BIN" >"$T/app.log" 2>&1 & APP=$!
sleep 2
U=http://127.0.0.1:8130
J='Content-Type: application/json'
want() { if [ "$2" = "$3" ]; then echo "  ok: $1"; else echo "  FAIL: $1 (got '$2', wanted '$3')"; FAIL=1; fi; }
field() { python3 -I -c "import sys,json; d=json.load(sys.stdin); print($1)"; }
post() { curl -s -X POST "$U$1" -H "$J" -d "$2"; }

# 1. two at a time, limited to 3 MB/s so that they overlap
post /api/settings '{"parallel":2,"limit":3000000}' >/dev/null
want "settings say 2 at a time" "$(curl -s $U/api/state | field "d['settings']['parallel']")" 2
for n in a b c; do post /api/downloads "{\"url\":\"http://127.0.0.1:9921/$n.bin\",\"dir\":\"$T/home\",\"connections\":1,\"sha256\":\"$( [ $n = a ] && echo $GOOD || echo 0000000000000000000000000000000000000000000000000000000000000000)\"}" >/dev/null; done
sleep 1.5
want "2 running at once, 1 waiting" "$(curl -s $U/api/state | field "sorted(x['state'] for x in d['downloads'])")" "['queued', 'running', 'running']"
sleep 9
post /api/settings '{"limit":0}' >/dev/null
sleep 4
S=$(curl -s $U/api/state)
want "all done" "$(echo "$S" | field "sorted(set(x['state'] for x in d['downloads']))")" "['done']"
want "right hash is accepted" "$(echo "$S" | field "[x['sha'] for x in d['downloads'] if x['name']=='a.bin'][0]")" 2
want "wrong hash is reported" "$(echo "$S" | field "[x['sha'] for x in d['downloads'] if x['name']=='b.bin'][0]")" 3
want "the wrong-hash file is kept" "$(test -f "$T/home/b.bin" && echo yes)" yes

post /api/settings '{"trash":true}' >/dev/null
# 2. the trash
post /api/fs/delete "{\"paths\":[\"$T/home/c.bin\"]}" >/dev/null
sleep 1
want "deleted file is gone from its place" "$(test -f "$T/home/c.bin" && echo still || echo gone)" gone
want "and is in the trash" "$(ls "$T/home/.ps4dm-trash" 2>/dev/null | grep -c 'c.bin$')" 1
post /api/settings '{"trash":false}' >/dev/null
post /api/fs/delete "{\"paths\":[\"$T/home/b.bin\"]}" >/dev/null
sleep 1
want "trash off: really deleted, nothing new in the trash" "$(ls "$T/home/.ps4dm-trash" | wc -l | tr -d ' ')" 1
post /api/settings '{"trash":true}' >/dev/null
post /api/fs/delete "{\"paths\":[\"$T/home/.ps4dm-trash\"]}" >/dev/null
sleep 1
want "deleting the trash folder deletes it for real" "$(test -d "$T/home/.ps4dm-trash" && echo still || echo gone)" gone

# 3. out-of-range values are ignored; the schedule is kept
post /api/settings '{"parallel":9,"sched_on":true,"sched_from":22,"sched_to":99,"tz":-180}' >/dev/null
want "parallel 9 is ignored" "$(curl -s $U/api/state | field "d['settings']['parallel']")" 2
want "hour 99 is ignored" "$(curl -s $U/api/state | field "d['settings']['sched_to']")" 7
want "from 22 taken" "$(curl -s $U/api/state | field "d['settings']['sched_from']")" 22
# a window that is closed right now holds a new download back
H=$(python3 -I -c "import time; print(int(((time.time()-3*3600)//3600)%24))")
post /api/settings "{\"sched_from\":$(( (H+2) % 24 )),\"sched_to\":$(( (H+4) % 24 ))}" >/dev/null
post /api/downloads "{\"url\":\"http://127.0.0.1:9921/a.bin\",\"dir\":\"$T/home\",\"name\":\"held.bin\",\"connections\":1}" >/dev/null
sleep 2
want "outside the window the download waits" "$(curl -s $U/api/state | field "[x['state'] for x in d['downloads'] if x['name']=='held.bin'][0]")" queued
post /api/settings '{"sched_on":false}' >/dev/null
sleep 4
want "window off: it runs" "$(curl -s $U/api/state | field "[x['state'] for x in d['downloads'] if x['name']=='held.bin'][0]")" done

# 4. export and import
curl -s $U/api/settings/export > "$T/exp.json"
want "export has no TorBox key" "$(grep -c torbox_key "$T/exp.json")" 0
post /api/settings '{"parallel":1,"limit":5000000}' >/dev/null
want "import answers ok" "$(curl -s -X POST $U/api/settings/import -H "$J" --data-binary @"$T/exp.json" | field "d['ok']")" True
want "import brings parallel back" "$(curl -s $U/api/state | field "d['settings']['parallel']")" 2
want "import of garbage is refused" "$(curl -s -o /dev/null -w '%{http_code}' -X POST $U/api/settings/import -H "$J" -d '{"x":1}')" 409
# 5. "Clear log" (0.16.59): the app's log, the service's and both .old; the page's next look gets the short log whole
L="$T/home/ps4dm"; echo segredo >> "$L/ps4dm.txt"; for x in ps4dm.txt.old daemon.txt daemon.txt.old; do echo segredo > "$L/$x"; done
OFF=$(curl -s -D - -o /dev/null $U/api/log | tr -d '\r' | sed -n 's/^X-Log-Offset: //p')
want "clear log answers ok" "$(curl -s -X DELETE $U/api/log | field "d['ok']")" True
want "no log keeps the old text" "$(grep -ls 'segredo\|held.bin' "$L"/ps4dm.txt* "$L"/daemon.txt* | wc -l | tr -d ' ')" 0
want "the .old files are gone" "$(ls "$L" | grep -c 'txt.old')" 0
post /api/settings '{"parallel":3}' >/dev/null
want "the app goes on writing its log" "$(curl -s $U/api/log | grep -c 'log cleared')" 1
NEW=$(curl -s -D - -o /dev/null "$U/api/log?since=$OFF" | tr -d '\r' | sed -n 's/^X-Log-Offset: //p')
want "the offset goes back, so the page starts over" "$([ "$NEW" -lt "$OFF" ] && echo yes)" yes
want "the settings stay" "$(curl -s $U/api/state | field "d['settings']['parallel']")" 3

[ $FAIL = 0 ] && echo "features_e2e: all passed" || { echo "features_e2e: FAILED"; tail -20 "$T/app.log"; }
exit $FAIL
