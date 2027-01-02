#!/bin/sh
# Extraction of 7z, tar, tar.gz, tar.xz, .gz and .xz end to end through the app's API.
#   sh tests/arc_e2e.sh build/host/ps4dm_host
set -u
export PS4DM_NO_GUARD=1 # the page asks for the TV's code; these scripts call the API directly
BIN=${1:-build/host/ps4dm_host}
T=$(mktemp -d); FAIL=0; APP=
trap 'kill $APP 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/src/sub/deep" "$T/src/vazio" "$T/home"
python3 -I - "$T" <<'PY'
import random, struct, sys
t = sys.argv[1]; s = t + "/src"; random.seed(11)
open(s + "/random.bin", "wb").write(bytes(random.getrandbits(8) for _ in range(1500000)))
open(s + "/text.txt", "w").write("".join("line %d of some quite repetitive text, abcabcabc\n" % i for i in range(100000)))
open(s + "/sub/deep/small.txt", "w").write("hello\n")
open(s + "/empty.dat", "wb").close()
open(s + "/acentuação ção.txt", "w").write("nome com acento\n")
exe = bytearray()
for i in range(30000): exe += bytes([0x55, 0x89, 0xE5, 0xE8]) + struct.pack("<i", random.randint(-100000, 100000)) + bytes(random.getrandbits(8) for _ in range(random.randint(0, 6)))
open(s + "/exe.bin", "wb").write(bytes(exe))
PY
python3 -I "$(dirname "$0")/mkarchives.py" "$T/out" "$T/src" || { echo "could not make the archives"; exit 1; }
PS4DM_HOME="$T/home" "$BIN" >"$T/app.log" 2>&1 & APP=$!
sleep 2
H="$T/home/z"; mkdir -p "$H"; cp "$T"/out/* "$H/"
api() { curl -s -X POST http://127.0.0.1:8130/api/fs/extract -H 'Content-Type: application/json' -d "$1"; }
job() { for i in $(seq 1 60); do
          S=$(curl -s http://127.0.0.1:8130/api/state | python3 -I -c "import sys,json; j=json.load(sys.stdin).get('job') or {}; print(j.get('state','none'), j.get('code',''), j.get('error',''))")
          case "$S" in running*) sleep 1 ;; *) echo "$S"; return ;; esac; done; echo timeout; }
ok() { if [ "$1" = "$2" ]; then echo "  $3: OK"; else echo "  $3: FAIL (got '$1', wanted '$2')"; FAIL=1; fi; }
same() { if diff -r "$1" "$2" >/dev/null 2>&1; then echo "  $3: files equal: OK"; else echo "  $3: files DIFFER: FAIL"; diff -rq "$1" "$2" | head -5; FAIL=1; fi; }
x() { # x archive [password] -> runs, prints the job result
  if [ -n "${2:-}" ]; then api "{\"path\":\"$H/$1\",\"to\":\"$H\",\"subfolder\":true,\"password\":\"$2\"}" >/dev/null
  else api "{\"path\":\"$H/$1\",\"to\":\"$H\",\"subfolder\":true}" >/dev/null; fi; job; }
good() { R=$(x "$1" "${3:-}"); ok "${R%% *}" "done" "$1"; same "$T/src" "$H/$2" "$1"; }
fails() { R=$(x "$1" "${3:-}"); case "$R" in failed\ $2*) echo "  $1 refused ($R): OK" ;; *) echo "  $1 should fail with $2: FAIL ($R)"; FAIL=1 ;; esac; }

echo "== 7z"
good lzma_solid.7z lzma_solid
good lzma2_enc_header.7z lzma2_enc_header
good lzma_nosolid.7z lzma_nosolid
good copy.7z copy
good deflate.7z deflate
good aes.7z aes segredo
good aes_nosolid.7z aes_nosolid "sécrèt ✓"
good aes_header.7z aes_header segredo
fails aes.7z need_password
fails aes.7z wrong_password errada
fails aes_header.7z need_password
fails aes_header.7z wrong_password errada
fails aes_nosolid.7z wrong_password errada
# filters
mkdir -p "$T/f1" "$T/f2" "$T/f3" "$T/f4"
cp "$T/src/exe.bin" "$T/f1/prog.exe"; cp "$T/f1/prog.exe" "$T/f3/prog.exe"; head -c 200000 "$T/src/random.bin" > "$T/f2/delta.dat"
for k in bcj:f1 bcjnew:f1 arm:f3 delta:f2; do n=${k%%:*}; d=${k##*:}
  x $n.7z >/dev/null; R=$(job 2>/dev/null); same "$T/$d" "$H/$n" "$n.7z"; done
fails evil.7z unsafe
[ -e "$H/escape.txt" ] && { echo "  ESCAPED: FAIL"; FAIL=1; } || echo "  nothing escaped: OK"
R=$(x symlink.7z); ok "${R%% *}" "done" "symlink.7z"; [ -e "$H/symlink/link-to-x" ] && { echo "  link was written: FAIL"; FAIL=1; } || echo "  link left out: OK"
R=$(x empty.7z); ok "${R%% *}" "done" "empty archive"
R=$(x onlyempty.7z); ok "${R%% *}" "done" "only empty things"; [ -f "$H/onlyempty/a/vazio.txt" ] && [ ! -s "$H/onlyempty/a/vazio.txt" ] && echo "  empty file made: OK" || { echo "  empty file: FAIL"; FAIL=1; }
fails cut.7z damaged
fails flip.7z damaged
# in parts
mkdir "$H/p1" "$H/p2" "$H/p3"; cp "$T"/out/parts.7z.* "$H/p1/"; cp "$T"/out/parts.7z.* "$H/p2/"; cp "$T"/out/parts.7z.* "$H/p3/"
api "{\"path\":\"$H/p1/parts.7z.001\",\"to\":\"$H/p1\",\"subfolder\":true}" >/dev/null; R=$(job); ok "${R%% *}" "done" "7z in parts from .001"; same "$T/src" "$H/p1/parts" "7z in parts"
api "{\"path\":\"$H/p2/parts.7z.002\",\"to\":\"$H/p2\",\"subfolder\":true,\"delete\":true}" >/dev/null; R=$(job); ok "${R%% *}" "done" "7z in parts from .002, delete"; same "$T/src" "$H/p2/parts" "7z in parts (middle)"
[ "$(ls "$H/p2" | grep -c 'parts.7z')" = 0 ] && echo "  all parts deleted: OK" || { echo "  parts left: FAIL"; FAIL=1; }
rm "$H/p3/parts.7z.003"; api "{\"path\":\"$H/p3/parts.7z.001\",\"to\":\"$H/p3\",\"subfolder\":true}" >/dev/null; R=$(job); case "$R" in failed*) echo "  7z with a part missing refused ($R): OK" ;; *) echo "  part missing: FAIL ($R)"; FAIL=1 ;; esac

echo "== tar"
mkdir -p "$T/pax_exp"
for a in ustar.tar gnu.tar pax.tar pax.tar.gz pax.tgz pax_crc64.tar.xz pax_crc32.tar.xz pax_none.tar.xz multi.tar.xz pax.txz; do
  base=$(echo "$a" | sed -E 's/\.(tar\.gz|tar\.xz|tgz|txz|tar)$//')
  R=$(x $a); ok "${R%% *}" "done" "$a"
  [ -d "$H/$base/proj" ] && diff -r "$T/src" "$H/$base/proj" >/dev/null && echo "  $a: content equal: OK" || { echo "  $a: content differs: FAIL"; FAIL=1; }
done
L=$(printf 'd%.0s' $(seq 60))/$(printf 'e%.0s' $(seq 60))/$(printf 'f%.0s' $(seq 60))
[ "$(cat "$H/gnu/$L/long-name.txt" 2>/dev/null)" = "long name via gnu extension" ] && echo "  GNU long name: OK" || { echo "  GNU long name: FAIL"; FAIL=1; }
[ -f "$H/pax/$L/pax-ação.txt" ] && echo "  pax long unicode name: OK" || { echo "  pax name: FAIL"; FAIL=1; }
fails evil.tar unsafe
R=$(x links.tar); ok "${R%% *}" "done" "links.tar"
[ -f "$H/links/real.txt" ] && [ -f "$H/links/after.txt" ] && [ ! -e "$H/links/sym" ] && [ ! -e "$H/links/hard" ] && [ "$(cat "$H/links/after.txt")" = after ] && echo "  links left out, the file after is right: OK" || { echo "  links: FAIL"; FAIL=1; }
fails flip.tar.gz damaged
fails cut.tar.gz damaged
fails cut.tar.xz damaged
fails flip.tar.xz damaged
fails cut.tar damaged
R=$(x notarchive.bin); case "$R" in failed*) echo "  not an archive refused ($R): OK" ;; *) echo "  not an archive: FAIL ($R)"; FAIL=1 ;; esac
R=$(x single.txt.gz); ok "${R%% *}" "done" "single.txt.gz"; cmp -s "$H/single.txt/single.txt" "$T/src/text.txt" && echo "  single gz content: OK" || { echo "  single gz: FAIL"; FAIL=1; }
R=$(x single.txt.xz); ok "${R%% *}" "done" "single.txt.xz"; cmp -s "$H/single.txt/single.txt" "$T/src/text.txt" 2>/dev/null || cmp -s "$H/single.txt-1/single.txt" "$T/src/text.txt" && echo "  single xz content: OK" || { echo "  single xz: FAIL"; ls "$H" | head -50; FAIL=1; }
echo "== rar (stored, volumes)"
mkdir -p "$T/rv" && python3 -I - "$T" <<'PY'
import sys
t = sys.argv[1]; s = t + "/src"
open(t + "/rv/a.bin", "wb").write(open(s + "/random.bin", "rb").read()[:700000])
import os
os.makedirs(t + "/rv/sub", exist_ok=True)
open(t + "/rv/sub/t.txt", "wb").write(open(s + "/text.txt", "rb").read()[:900000])
open(t + "/rv/empty.txt", "wb").close()
open(t + "/rv/last.txt", "wb").write(b"the end\n")
os.makedirs(t + "/ro/b", exist_ok=True)
open(t + "/ro/a.bin", "wb").write(open(s + "/random.bin", "rb").read()[:5000])
open(t + "/ro/b/c.txt", "wb").write(b"hello rar\n")
PY
R=$(x one.part1.rar); ok "${R%% *}" "done" "one.part1.rar"; same "$T/ro" "$H/one" "single rar"
mkdir "$H/rv1" "$H/rv2" "$H/rv3"; for d in rv1 rv2 rv3; do cp "$T"/out/vol.part*.rar "$H/$d/"; done
api "{\"path\":\"$H/rv1/vol.part1.rar\",\"to\":\"$H/rv1\",\"subfolder\":true}" >/dev/null; R=$(job); ok "${R%% *}" "done" "rar volumes from part1"; same "$T/rv" "$H/rv1/vol" "rar volumes"
api "{\"path\":\"$H/rv2/vol.part3.rar\",\"to\":\"$H/rv2\",\"subfolder\":true,\"delete\":true}" >/dev/null; R=$(job); ok "${R%% *}" "done" "rar volumes from part3, delete"; same "$T/rv" "$H/rv2/vol" "rar volumes (part3)"
[ "$(ls "$H/rv2" | grep -c 'vol.part')" = 0 ] && echo "  all volumes deleted: OK" || { echo "  volumes left: FAIL"; FAIL=1; }
rm "$H/rv3/vol.part3.rar"; api "{\"path\":\"$H/rv3/vol.part1.rar\",\"to\":\"$H/rv3\",\"subfolder\":true}" >/dev/null; R=$(job); case "$R" in failed*) echo "  a volume missing refused ($R): OK" ;; *) echo "  volume missing: FAIL ($R)"; FAIL=1 ;; esac
echo "== rar 4 (stored, the older format)"
R=$(x r4one.rar); ok "${R%% *}" "done" "r4one.rar"; same "$T/ro" "$H/r4one" "single rar4"
mkdir "$H/r4v"; cp "$T"/out/r4vol.part*.rar "$H/r4v/"
api "{\"path\":\"$H/r4v/r4vol.part1.rar\",\"to\":\"$H/r4v\",\"subfolder\":true}" >/dev/null; R=$(job); ok "${R%% *}" "done" "rar4 volumes from part1"; same "$T/rv" "$H/r4v/r4vol" "rar4 volumes"
mkdir "$H/r4o"; cp "$T"/out/r4old.rar "$H/r4o/"; cp "$T"/out/r4old.r[0-9][0-9] "$H/r4o/"
api "{\"path\":\"$H/r4o/r4old.rar\",\"to\":\"$H/r4o\",\"subfolder\":true}" >/dev/null; R=$(job); ok "${R%% *}" "done" "rar4 old naming (.r00)"; same "$T/rv" "$H/r4o/r4old" "rar4 .r00 volumes"
mkdir "$H/r4e"; cp "$T"/out/r4end.part*.rar "$H/r4e/"
api "{\"path\":\"$H/r4e/r4end.part1.rar\",\"to\":\"$H/r4e\",\"subfolder\":true}" >/dev/null; R=$(job); ok "${R%% *}" "done" "rar4 with ENDARC blocks"; same "$T/rv" "$H/r4e/r4end" "rar4 ENDARC volumes"
R=$(x r4comp.rar); case "$R" in failed\ unsupported*) echo "  compressed rar4 refused ($R): OK" ;; *) echo "  compressed rar4 should be refused: FAIL ($R)"; FAIL=1 ;; esac
mkdir "$H/r4g"; cp "$T"/out/r4old.rar "$H/r4g/"; cp "$T"/out/r4old.r[0-9][0-9] "$H/r4g/"; ls "$H"/r4g/r4old.r[0-9][0-9] | tail -2 | xargs rm
api "{\"path\":\"$H/r4g/r4old.rar\",\"to\":\"$H/r4g\",\"subfolder\":true}" >/dev/null; R=$(job); case "$R" in failed*) echo "  rar4, the last volume missing refused ($R): OK" ;; *) echo "  rar4 volume missing: FAIL ($R)"; FAIL=1 ;; esac
mkdir -p "$T/r4d/one/two"; printf 'folders as WinRAR writes them\n' > "$T/r4d/one/two/c.txt"; R=$(x r4dir.rar); ok "${R%% *}" "done" "r4dir.rar"; same "$T/r4d" "$H/r4dir" "rar4 folders"
echo "== rar (encrypted headers)"
mkdir -p "$T/rh" && python3 -I - "$T" <<'PY'
import sys
t = sys.argv[1]; s = t + "/src"
open(t + "/rh/a.bin", "wb").write(open(s + "/random.bin", "rb").read()[:700000])
open(t + "/rh/last.txt", "wb").write(b"the end\n")
PY
cp "$T"/out/henc.part1.rar "$H/"; mkdir "$H/rhv"; cp "$T"/out/hencv.part*.rar "$H/rhv/"
R=$(x henc.part1.rar); ok "${R%% *}" "failed" "header-encrypted rar asks for the password"
R=$(x henc.part1.rar wrong); ok "${R%% *}" "failed" "header-encrypted rar, wrong password"
R=$(x henc.part1.rar secret); ok "${R%% *}" "done" "header-encrypted rar"; same "$T/ro" "$H/henc" "header-encrypted rar"
api "{\"path\":\"$H/rhv/hencv.part1.rar\",\"to\":\"$H/rhv\",\"subfolder\":true,\"password\":\"secret\"}" >/dev/null; R=$(job); ok "${R%% *}" "done" "header-encrypted rar in volumes"; same "$T/rh" "$H/rhv/hencv" "header-encrypted volumes"
echo "== rar (encrypted files in volumes, headers in the clear)"
for k in fencv fencs fenco fencw; do
  mkdir "$H/$k"; cp "$T"/out/$k.part*.rar "$H/$k/"
  api "{\"path\":\"$H/$k/$k.part1.rar\",\"to\":\"$H/$k\",\"subfolder\":true}" >/dev/null; R=$(job); ok "${R%% *}" "failed" "$k asks for the password"
  api "{\"path\":\"$H/$k/$k.part1.rar\",\"to\":\"$H/$k\",\"subfolder\":true,\"password\":\"wrong\"}" >/dev/null; R=$(job); ok "${R%% *}" "failed" "$k wrong password"
  api "{\"path\":\"$H/$k/$k.part1.rar\",\"to\":\"$H/$k\",\"subfolder\":true,\"password\":\"secret\"}" >/dev/null; R=$(job); ok "${R%% *}" "done" "$k with the password"; same "$T/rh" "$H/$k/$k" "$k content"
done
echo "== rar (unpacked size unknown)"
vol() { api "{\"path\":\"$H/$1/$1.part1.rar\",\"to\":\"$H/$1\",\"subfolder\":true,\"password\":\"${2:-}\"}" >/dev/null; job; }
for k in litc unkall unkfirst unkcall unkcfirst; do
  mkdir "$H/$k"; cp "$T"/out/$k.part*.rar "$H/$k/"
  R=$(vol $k); ok "${R%% *}" "done" "$k"; same "$T/rh" "$H/$k/$k" "$k content"
done
for k in unkeall unkefirst unkoall unkofirst unkxall unkxfirst; do
  mkdir "$H/$k"; cp "$T"/out/$k.part*.rar "$H/$k/"
  R=$(vol $k); ok "${R%% *}" "failed" "$k asks for the password"
  R=$(vol $k wrong); ok "${R%% *}" "failed" "$k wrong password"
  R=$(vol $k secret); ok "${R%% *}" "done" "$k with the password"; same "$T/rh" "$H/$k/$k" "$k content"
done
for k in unkall unkcall; do # a byte changed in the data, or a volume cut short: never "done", and the archive stays
  mkdir "$H/$k-bad"; cp "$T"/out/$k.part*.rar "$H/$k-bad/"
  python3 -I -c "import sys; f=open(sys.argv[1],'r+b'); f.seek(200000); b=f.read(1); f.seek(200000); f.write(bytes([b[0]^255]))" "$H/$k-bad/$k.part1.rar"
  api "{\"path\":\"$H/$k-bad/$k.part1.rar\",\"to\":\"$H/$k-bad\",\"subfolder\":true,\"delete\":true}" >/dev/null; R=$(job); ok "${R%% *}" "failed" "$k damaged"
  ok "$(ls "$H/$k-bad" | grep -c part)" "$(ls "$T"/out/$k.part*.rar | wc -l | tr -d ' ')" "$k damaged: the archive is kept"
done
[ $FAIL = 0 ] && echo "arc_e2e: all good" || echo "arc_e2e: FAILED"
exit $FAIL
