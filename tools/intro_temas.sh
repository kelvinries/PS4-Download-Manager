#!/bin/bash
# Makes assets/temas/tema_<classic|glass|gold|blue|aurora|ruby|panel|waves>.bin from assets/intro-src/temas.html (needs Edge on Windows; some 20 minutes for the three)
# and checks every frame of every language with the app's own decoder. "semquadros" first: use the strips already in build/intro/.
set -e
HERE=$(cd "$(dirname "$0")/.." && pwd); cd "$HERE"; D=build/intro; mkdir -p "$D" assets/temas
if [ "$1" = semquadros ]; then shift; else
    bash tools/intro_quadros.sh ${@:-classico vidro ouro azul aurora rubi painel ondas}
    case " ${@:-painel} " in *" painel "*) UM="0 35" bash tools/intro_quadros.sh painel;; esac
fi
gcc -O2 tools/intro_pack3.c -lz -o "$D/pack3"
gcc -O2 -w -Isrc tools/intro_check.c src/intro.c src/inflate.c -lz -lpthread -o "$D/check"
one() {
    case $1 in classico) n=classic;; vidro) n=glass;; ouro) n=gold;; azul) n=blue;; aurora) n=aurora;; rubi) n=ruby;; painel) n=panel;; ondas) n=waves;; esac
    # the Painel's frames 0 to 35 are made one by one, without the texts, which come later: they stand for the strips 00 to 03
    q=2; m=2; case $1 in ouro|rubi) q=2,1; m=3;; esac
    U=""; [ $1 = painel ] && U=$(ls $D/painel-um-*.png)
    for l in no pt en tr; do
        x=$U; for p in $D/$1-$l-*.png; do case $p in *painel-*-0[0-3].png) ;; *) x="$x $p";; esac; done
        printf -v $l %s "$x"
    done
    "$D/pack3" assets/temas/tema_$n.bin 30 $q assets/intro_pt.bin $no -- $pt -- $en -- $tr
    # the heavy ones: in 4 parts, which the console unpacks at the same time
    case $1 in painel|ondas|ouro|rubi) python3 tools/intro_split.py assets/temas/tema_$n.bin "$D/$n-4.bin" && mv "$D/$n-4.bin" assets/temas/tema_$n.bin;; esac
    k=0; for l in pt en tr; do "$D/check" assets/temas/tema_$n.bin $k $m ${!l}; k=$((k+1)); done
}
for t in ${@:-classico vidro ouro azul aurora rubi painel ondas}; do one $t; done
