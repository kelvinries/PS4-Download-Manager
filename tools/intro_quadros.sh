#!/bin/bash
# intro_quadros.sh <theme...>: the frames of the themes' intros (assets/intro-src/temas.html) into build/intro/, as strips of 9.
# With "f=N" as last word: only frame N of each theme, in Portuguese. Needs Edge on Windows.
HERE=$(cd "$(dirname "$0")/.." && pwd); D="$HERE/build/intro"; mkdir -p "$D"
EX="/mnt/c/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"
WT=$(cd /mnt/c && cmd.exe /c "echo %TEMP%" 2>/dev/null | tr -d '\r')\\ps4dm-ui; U=$(wslpath "$WT"); mkdir -p "$U"
P=8142; (cd "$HERE/assets/intro-src" && exec python3 "$HERE/tools/intro_espera.py" $P >/dev/null 2>&1) & SRV=$!; trap 'kill $SRV' EXIT; sleep 1
# ouro, rubi: scenes painted by a script once their letters are in, in a page of their own
shot() { local pg; case $2 in s=ouro*) pg=cena-ouro.html;; s=rubi*) pg=cena-rubi.html;; *) pg=temas.html;; esac; for try in 1 2; do timeout 60 "$EX" --headless=new --hide-scrollbars --no-first-run --force-device-scale-factor=1 --user-data-dir="$WT\\$4" --window-size=1920,$3 --screenshot="$WT\\$1.png" "http://localhost:$P/$pg?$2" >/dev/null 2>&1; [ -s "$U/$1.png" ] && mv "$U/$1.png" "$D/$1.png" && return; done; echo "FAILED $1"; }
for last; do :; done
J=""
if [ "${last#f=}" != "$last" ]; then
    n=0; for t; do [ "$t" = "$last" ] || { shot "$t-$last" "s=$t&$last" 1080 w$n & J="$J $!"; n=$((n+1)); }; done; wait $J; exit
fi
# UM="0 35": only these frames, without the texts of a language, one picture each (build/intro/<theme>-um-NNN.png). In a strip, Edge
# leaves out parts of what is turned in 3D low down in it: pieces of the Painel's blocks were missing in frames 7, 8, 16 and 25 (0.0.151)
if [ -n "$UM" ]; then
    one() { for t; do for f in $(seq $UM); do [ $((f % 4)) = $w ] && shot "$t-um-$(printf %03d $f)" "s=$t&l=no&f=$f" 1080 w$w; done; done; }
    for w in 0 1 2 3; do one "$@" & J="$J $!"; done; wait $J; echo fim; exit
fi
# SO="en tr": only these languages
L=""; for t; do for l in ${SO:-no pt en tr}; do M=19; [ $l != no ] && [ $t != vidro ] && [ $t != ouro ] && [ $t != rubi ] && M=06; [ -n "$ATE" ] && M=$ATE # ATE=02: only the first strips, when only the start changed. Nothing moves behind the texts of the others once they are in: the packer takes the rest from "no"
for n in $(seq -w 0 $M | sed 's/^\(.\)$/0\1/'); do L="$L $t:$l:$n"; done; done; done
work() { i=0; for e in $L; do [ $((i % 4)) = $1 ] && { IFS=: read t l n <<< "$e"; shot "$t-$l-$n" "s=$t&l=$l&n=$((10#$n))" 9720 w$1; }; i=$((i+1)); done; }
for w in 0 1 2 3; do work $w & J="$J $!"; done; wait $J; echo fim
