#!/bin/bash
# Sends a pkg to the PS4 (GoldHEN's FTP) and compares every byte there with the PC's: the 0.0.162 arrived with a damaged block and the right size.
#   bash tools/envia-pkg.sh FILE [NAME THERE] [minutes to wait for the FTP]
F=$1; N=${2:-$(basename "$1")}; W=${3:-0}; U=ftp://${PS4_FTP:-192.168.1.80:2121}/data/pkg; T=$(stat -c %s "$F"); Q=$(( (T+3)/4 ))
fim=$(( $(date +%s) + W*60 ))
until curl -s -m 6 -o /dev/null "$U/"; do [ "$(date +%s)" -ge $fim ] && { echo "o FTP nao respondeu"; exit 2; }; sleep 5; done
for v in 1 2 3; do
    curl -sS --connect-timeout 8 --speed-limit 1000 --speed-time 30 -T "$F" "$U/$N.parte" || { echo "envio $v falhou"; sleep 5; continue; }
    p=(); for i in 0 1 2 3; do a=$((i*Q)); b=$((a+Q-1)); [ $b -ge "$T" ] && b=$((T-1))
        (set -o pipefail; curl -s --connect-timeout 8 --speed-limit 1000 --speed-time 30 -r $a-$b "$U/$N.parte" | cmp -s - <(tail -c +$((a+1)) "$F" | head -c $((b-a+1)))) & p+=($!); done
    ok=1; for x in "${p[@]}"; do wait "$x" || ok=0; done
    if [ $ok = 1 ]; then curl -sS -m 20 -o /dev/null -Q "-RNFR /data/pkg/$N.parte" -Q "-RNTO /data/pkg/$N" "$U/"; curl -s -m 8 "$U/" | grep -F "$N"; echo "conferido: todos os $T bytes iguais (tentativa $v)"; exit 0; fi
    echo "tentativa $v: chegou diferente, enviando de novo"
done
exit 1
