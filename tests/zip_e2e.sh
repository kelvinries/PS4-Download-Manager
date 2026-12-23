#!/bin/sh
# Zip extraction end to end: zips made by Python and by the zip command (stored, deflate, zip64, a
# password, folders, an empty file, a name that tries to leave the folder) are extracted through the app's
# API and the result is compared with the originals.
#   sh tests/zip_e2e.sh build/host/ps4dm_host
set -u
export PS4DM_NO_GUARD=1 # the page asks for the TV's code; these scripts call the API directly
BIN=${1:-build/host/ps4dm_host}
T=$(mktemp -d); FAIL=0; APP=
trap 'kill $APP 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/home" "$T/src/sub/deep" "$T/src/vazio"
python3 -I - "$T" <<'PY'
import os, random, sys, zipfile
t = sys.argv[1]; s = t + "/src"
random.seed(7)
open(s + "/random.bin", "wb").write(bytes(random.getrandbits(8) for _ in range(3000000)))
open(s + "/text.txt", "w").write("".join("line %d of some quite repetitive text, abcabcabc\n" % i for i in range(400000)))
open(s + "/sub/deep/small.txt", "w").write("hello\n")
open(s + "/empty.dat", "wb").close()
open(s + "/acentuação ção.txt", "w").write("nome com acento\n")
mix = bytearray()
for i in range(300):
    mix += bytes(random.getrandbits(8) for _ in range(random.randint(10, 5000))) + b"X" * random.randint(100, 30000)
open(s + "/mix.bin", "wb").write(bytes(mix))
def build(name, method, level=None, zip64=False):
    with zipfile.ZipFile(t + "/" + name, "w", method, compresslevel=level) as z:
        for root, dirs, files in os.walk(s):
            for d in dirs:
                z.write(os.path.join(root, d), os.path.relpath(os.path.join(root, d), s) + "/")
            for f in files:
                p = os.path.join(root, f); a = os.path.relpath(p, s)
                with z.open(zipfile.ZipInfo.from_file(p, a), "w", force_zip64=zip64) as o:
                    o.write(open(p, "rb").read())
build("deflate.zip", zipfile.ZIP_DEFLATED, 6)
build("fast.zip", zipfile.ZIP_DEFLATED, 1)
build("best.zip", zipfile.ZIP_DEFLATED, 9)
build("stored.zip", zipfile.ZIP_STORED)
build("zip64.zip", zipfile.ZIP_DEFLATED, 6, True)
with zipfile.ZipFile(t + "/evil.zip", "w") as z:
    z.writestr("../escape.txt", "no")
    z.writestr("ok.txt", "fine")
open(t + "/bad.zip", "wb").write(open(t + "/deflate.zip", "rb").read()[:5000])
PY
( cd "$T/src" && zip -q -r -P segredo "$T/senha.zip" random.bin sub text.txt )
PS4DM_HOME="$T/home" "$BIN" >"$T/app.log" 2>&1 & APP=$!
sleep 2
mkdir "$T/home/z"; for f in deflate fast best stored zip64 evil bad senha; do cp "$T/$f.zip" "$T/home/z/"; done
H="$T/home/z"
api() { curl -s -X POST http://127.0.0.1:8130/api/fs/extract -H 'Content-Type: application/json' -d "$1"; }
job() { for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30; do
          S=$(curl -s http://127.0.0.1:8130/api/state | python3 -I -c "import sys,json; j=json.load(sys.stdin).get('job') or {}; print(j.get('state','none'), j.get('code',''), j.get('error',''))")
          case "$S" in running*) sleep 1 ;; *) echo "$S"; return ;; esac; done; echo timeout; }
ok() { if [ "$1" = "$2" ]; then echo "  $3: OK"; else echo "  $3: FAIL (got '$1', wanted '$2')"; FAIL=1; fi; }
same() { if diff -r "$1" "$2" >/dev/null 2>&1; then echo "  $3: files equal: OK"; else echo "  $3: files DIFFER: FAIL"; FAIL=1; fi; }

for f in deflate fast best stored zip64; do
  api "{\"path\":\"$H/$f.zip\",\"to\":\"$H\",\"subfolder\":true}" >/dev/null
  R=$(job); ok "${R%% *}" "done" "$f.zip"
  same "$T/src" "$H/$f" "$f.zip"
done
api "{\"path\":\"$H/evil.zip\",\"to\":\"$H\",\"subfolder\":true}" >/dev/null
R=$(job); echo "evil.zip: $R"; [ -e "$H/escape.txt" ] && { echo "  ESCAPED the folder: FAIL"; FAIL=1; } || echo "  nothing escaped: OK"
api "{\"path\":\"$H/bad.zip\",\"to\":\"$H\",\"subfolder\":true}" >/dev/null
R=$(job); echo "bad.zip (cut): $R"; case "$R" in failed*) echo "  refused: OK" ;; *) echo "  should fail: FAIL"; FAIL=1 ;; esac
api "{\"path\":\"$H/senha.zip\",\"to\":\"$H\",\"subfolder\":true}" >/dev/null
R=$(job); ok "$R" "failed need_password password needed" "senha.zip without password"
api "{\"path\":\"$H/senha.zip\",\"to\":\"$H\",\"subfolder\":true,\"password\":\"errada\"}" >/dev/null
R=$(job); case "$R" in failed\ wrong_password*) echo "  wrong password refused: OK" ;; *) echo "  wrong password: FAIL ($R)"; FAIL=1 ;; esac
api "{\"path\":\"$H/senha.zip\",\"to\":\"$H\",\"subfolder\":true,\"password\":\"segredo\"}" >/dev/null
R=$(job); ok "${R%% *}" "done" "senha.zip with password"
mkdir -p "$T/ref" && cp -r "$T/src/random.bin" "$T/src/sub" "$T/src/text.txt" "$T/ref/"
same "$T/ref" "$H/senha" "senha.zip"
# no subfolder: straight into a folder, and nothing that exists is replaced
mkdir "$H/direto"; api "{\"path\":\"$H/stored.zip\",\"to\":\"$H/direto\",\"subfolder\":false}" >/dev/null
R=$(job); ok "${R%% *}" "done" "straight into a folder"
api "{\"path\":\"$H/stored.zip\",\"to\":\"$H/direto\",\"subfolder\":false}" >/dev/null
R=$(job); case "$R" in failed\ exists*) echo "  existing names not replaced: OK" ;; *) echo "  should refuse: FAIL ($R)"; FAIL=1 ;; esac
# a loose file whose name is taken gets a free name, the old one stays; a taken folder stops it and leaves nothing
mkdir "$H/solto"; echo antigo > "$H/solto/nfo.txt"; echo antigo > "$H/solto/jogo.pkg"
python3 -I - "$H" <<'PY'
import sys, zipfile
h = sys.argv[1]
with zipfile.ZipFile(h + "/solto.zip", "w") as z:
    z.writestr("dentro/a.txt", "a"); z.writestr("nfo.txt", "novo"); z.writestr("nfo (1).txt", "um"); z.writestr("jogo.pkg", "pkgnovo")
PY
api "{\"path\":\"$H/solto.zip\",\"to\":\"$H/solto\",\"subfolder\":false}" >/dev/null
R=$(job); ok "${R%% *}" "done" "loose names taken: goes on"
ok "$(cat "$H/solto/nfo.txt" "$H/solto/jogo.pkg" | tr '\n' ' ')" "antigo antigo " "the old files are untouched"
ok "$(cat "$H/solto/jogo (1).pkg")" "pkgnovo" "the new one is beside it"
ok "$(cat "$H/solto"/nfo\ *.txt | tr -d '\n' | fold -w1 | sort | tr -d '\n')" "$(printf novoum | fold -w1 | sort | tr -d '\n')" "both new texts were kept"
ok "$(ls "$H/solto" | wc -l | tr -d ' ')" "6" "nothing lost, nothing left over"
api "{\"path\":\"$H/solto.zip\",\"to\":\"$H/solto\",\"subfolder\":false}" >/dev/null
R=$(job); ok "$R" "failed exists dentro" "a taken folder still stops it"
ok "$(ls "$H/solto" | wc -l | tr -d ' ')" "6" "and leaves nothing behind"
# delete after
cp "$T/fast.zip" "$H/apagar.zip"; api "{\"path\":\"$H/apagar.zip\",\"to\":\"$H\",\"subfolder\":true,\"delete\":true}" >/dev/null
R=$(job); ok "${R%% *}" "done" "delete after"; [ -e "$H/apagar.zip" ] && { echo "  the zip was not deleted: FAIL"; FAIL=1; } || echo "  zip deleted: OK"

# ---- split zips: the parts are found in the folder from any of them ----
( cd "$T/src" && zip -q -r -s 1m "$T/split.zip" . ) || { echo "zip -s not available"; FAIL=1; }
NP=$(ls "$T"/split.z* 2>/dev/null | wc -l); echo "split by the zip command: $NP parts"
mkdir "$H/s1" "$H/s2" "$H/s3" "$H/s4" "$H/s5" "$H/s6" "$H/s7" "$H/s8"
cp "$T"/split.z* "$H/s1/"
api "{\"path\":\"$H/s1/split.z01\",\"to\":\"$H/s1\",\"subfolder\":true}" >/dev/null
R=$(job); ok "${R%% *}" "done" "split zip from the first part (.z01)"; same "$T/src" "$H/s1/split" "split zip, first part"
cp "$T"/split.z* "$H/s2/"
api "{\"path\":\"$H/s2/split.zip\",\"to\":\"$H/s2\",\"subfolder\":true}" >/dev/null
R=$(job); ok "${R%% *}" "done" "split zip from the last part (.zip)"; same "$T/src" "$H/s2/split" "split zip, last part"
cp "$T"/split.z* "$H/s3/"
api "{\"path\":\"$H/s3/split.z02\",\"to\":\"$H/s3\",\"subfolder\":true,\"delete\":true}" >/dev/null
R=$(job); ok "${R%% *}" "done" "split zip from a middle part, delete after"; same "$T/src" "$H/s3/split" "split zip, middle part"
LEFT=$(ls "$H/s3" | grep -c "split\.z"); ok "$LEFT" "0" "all the parts deleted"
# cut in pieces by split(1): name.zip.001 ...
split -b 1500000 -d -a 3 --numeric-suffixes=1 "$T/deflate.zip" "$H/s4/cut.zip."
api "{\"path\":\"$H/s4/cut.zip.001\",\"to\":\"$H/s4\",\"subfolder\":true}" >/dev/null
R=$(job); ok "${R%% *}" "done" "zip cut in pieces, from .001"; same "$T/src" "$H/s4/cut" "zip cut in pieces"
split -b 1500000 -d -a 3 --numeric-suffixes=1 "$T/deflate.zip" "$H/s5/cut.zip."
api "{\"path\":\"$H/s5/cut.zip.002\",\"to\":\"$H/s5\",\"subfolder\":true}" >/dev/null
R=$(job); ok "${R%% *}" "done" "zip cut in pieces, from .002"; same "$T/src" "$H/s5/cut" "zip cut in pieces, from .002"
# a part missing
cp "$T"/split.z* "$H/s6/"; rm "$H/s6/split.z02"
api "{\"path\":\"$H/s6/split.z01\",\"to\":\"$H/s6\",\"subfolder\":true}" >/dev/null
R=$(job); case "$R" in failed\ missing*) echo "  missing middle part named: OK ($R)" ;; *) echo "  missing part: FAIL ($R)"; FAIL=1 ;; esac
cp "$T"/split.z* "$H/s7/"; rm "$H/s7/split.zip"
api "{\"path\":\"$H/s7/split.z01\",\"to\":\"$H/s7\",\"subfolder\":true}" >/dev/null
R=$(job); case "$R" in failed\ missing*) echo "  missing last part named: OK ($R)" ;; *) echo "  missing last part: FAIL ($R)"; FAIL=1 ;; esac
# names in capitals on the drive
for f in "$T"/split.z*; do b=$(basename "$f"); cp "$f" "$H/s8/$(echo "$b" | tr a-z A-Z)"; done
api "{\"path\":\"$H/s8/SPLIT.Z01\",\"to\":\"$H/s8\",\"subfolder\":true}" >/dev/null
R=$(job); ok "${R%% *}" "done" "part names in capitals"; same "$T/src" "$H/s8/SPLIT" "capitals"
[ $FAIL = 0 ] && echo "zip_e2e: all good" || echo "zip_e2e: FAILED"
exit $FAIL
