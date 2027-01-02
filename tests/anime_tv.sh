#!/bin/sh
# Builds and runs tests/anime_tv.c (XF: more compiler options, e.g. -fsanitize=address). sh tests/anime_tv.sh <folder> <language>
set -e
mkdir -p "$1"
B="$1/anime_tv"
CORE="src/util.c src/log.c src/json.c src/ui.c src/ui_anime.c src/ui_ouro.c src/ui_azul.c src/ui_aurora.c src/ui_rubi.c src/ui_painel.c src/ui_ondas.c src/type.c src/qr.c src/filme.c src/tvfilme.c src/theme.c src/inflate.c"
[ -x "$B" ] || cc -std=c11 -O2 -g ${XF:-} -w -Isrc -Ibuild/host/gen -D_DEFAULT_SOURCE -DFILME_PATH='"assets/temas/filme_anime.bin"' -DFILME_INTRO='"assets/temas/filme_intro.bin"' tests/anime_tv.c $CORE ${LIB:-} -lpthread -lm -o "$B"
"$B" "$1" "$2"
