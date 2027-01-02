#!/bin/sh
# Monta release/<versao>/ com tudo o que vai numa release do GitHub (docs/ATUALIZACOES.md, seção 5):
#   PS4DM-<versao>.pkg           o app (o aviso de atualização baixa este)
#   PS4DM-<versao>.pkg.sha256    a conferência, no formato do sha256sum
#   PS4DM-<versao>-source.zip    o código (a GPL-3.0 exige oferecê-lo junto com o pacote)
#   NOTAS.md                     rascunho das notas da versão, para colar no GitHub
#   SHA256SUMS.txt               os códigos de todos os arquivos
# Uso: sh tools/release.sh [caminho do .pkg]   (sem caminho: o PS4DM-<versao>.pkg da raiz do projeto)
set -eu
cd "$(dirname "$0")/.."
VER=$(sed -n 's/.*PSDM_VERSION "\(.*\)"/\1/p' src/version.h | head -1)
PKG=${1:-PS4DM-$VER.pkg}
[ -f "$PKG" ] || { echo "pkg não encontrado: $PKG (rode tools/build-ps4.sh antes)"; exit 1; }
# o pkg tem que ser o app de verdade, não o de teste (BREW09999)
CID=$(dd if="$PKG" bs=1 skip=64 count=36 2>/dev/null)
case "$CID" in
    IV0000-BREW00084_00-*) ;;
    *) echo "este pkg não é o PS4 Download Manager (CONTENT_ID $CID)"; exit 1 ;;
esac
OUT=release/$VER
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$PKG" "$OUT/PS4DM-$VER.pkg"
(cd "$OUT" && sha256sum "PS4DM-$VER.pkg" > "PS4DM-$VER.pkg.sha256")
# o código: sem compilados, pacotes, zips antigos nem nada do console
# nem as anotações internas (diário, roteiros, testes no console) e o que sobrou do PS5 (0.16.45)
zip -qr "$OUT/PS4DM-$VER-source.zip" . -x 'build/*' 'release/*' '.git/*' '*.pkg' '*.zip' '*.elf' '*/__pycache__/*' \
    'daemon/README.md' 'daemon/hello/*' 'docs/ROTEIROS-VIDEO.md' 'docs/images/tutorial-*' 'release-repo/*' \
    'teste-atualizacao/*' 'anotacoes/*' 'tools/mock_server.py' 'assets/launcher/*' 'SPECS.md' '*/gen/*' 'tools/report-worker/node_modules/*' 'tools/report-worker/.wrangler/*' 'tools/report-worker/package*.json' \
    '*/.wrangler/*' '*/node_modules/*' 'assets/intro-src/maquetes-tv/*' 'assets/temas/tema_glass.bin' 'docs/pendente-*' 'docs/IDEIAS.md'
# 0.16.62: nada da conta da Cloudflare (o cache do wrangler tem o nome dela) nem do e-mail pode sair no zip
if unzip -l "$OUT/PS4DM-$VER-source.zip" | grep -E '\.wrangler|node_modules|\.env|token|painel-chave'; then echo "ERRO: arquivo privado no zip do código"; exit 1; fi
if [ -f "release-repo/NOTAS-v$VER.md" ]; then cp "release-repo/NOTAS-v$VER.md" "$OUT/NOTAS.md"
else sed "s/VERSAO/$VER/g" release-repo/NOTAS-MODELO.md > "$OUT/NOTAS.md"; fi
# o app lê até 6143 bytes das notas: o que passar disso (o inglês, no fim) some do cartão
[ "$(wc -c < "$OUT/NOTAS.md")" -le 6100 ] || { echo "NOTAS.md passa de 6100 bytes: o app cortaria o fim"; exit 1; }
(cd "$OUT" && sha256sum "PS4DM-$VER.pkg" "PS4DM-$VER-source.zip" > SHA256SUMS.txt)
# o pkg com nome fixo (link do README) e a extensão, feita por tools/build-ext.sh
cp "$PKG" "$OUT/PS4DM.pkg"
EV=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' extension/manifest.json | head -1)
cp "build/PS4DM-extensao-$EV.zip" "$OUT/"; cp "build/PS4DM-extensao.zip" "$OUT/"
echo "pronto: $OUT"
ls -l "$OUT"
echo
echo "Próximo passo: publicar em https://github.com/<usuario>/PS4-Download-Manager/releases/new com a tag v$VER"
echo "(passo a passo em docs/ATUALIZACOES.md, seção 5.2)."
