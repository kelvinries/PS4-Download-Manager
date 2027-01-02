#!/bin/sh
# The themes: the choice, the page in each theme, the choice kept after a restart.
#   sh tests/theme_e2e.sh build/host/ps4dm_host
set -u
export PS4DM_NO_GUARD=1
BIN=${1:-build/host/ps4dm_host}
T=$(mktemp -d); FAIL=0; APP=
trap 'kill $APP 2>/dev/null; rm -rf "$T"' EXIT
mkdir -p "$T/home"
U=http://127.0.0.1:8130
start() { PS4DM_HOME="$T/home" "$BIN" >"$T/app.log" 2>&1 & APP=$!; sleep 2; }
want() { if [ "$2" = "$3" ]; then echo "  ok: $1"; else echo "  FAIL: $1 (got '$2', wanted '$3')"; FAIL=1; fi; }
now() { curl -s $U/api/state | python3 -I -c "import sys,json; print(json.load(sys.stdin)['theme'])"; }
pick() { curl -s -o /dev/null -w '%{http_code}' -X POST $U/api/theme -H 'Content-Type: application/json' -d "{\"theme\":\"$1\"}"; }
themed() { curl -s $U/ > "$T/page.html"; python3 -I - "$T/page.html" web/index.html web/tema-$1.css web/tema-$1.js <<'P'
import sys
got, page, css, js = (open(x, "rb").read() for x in sys.argv[1:])
a, b = page.index(b"</head>"), page.index(b"</body>")
print("yes" if got == page[:a] + b"<style>\n" + css + b"</style>\n" + page[a:b] + b"<script>\n" + js + b"</script>\n" + page[b:] else "no")
P
}
start
want "classic at first" "$(now)" classic
want "the classic page is index.html plus its files" "$(themed classico)" yes
for p in anime:anime gold:ouro blue:azul aurora:aurora panel:painel waves:ondas ruby:rubi; do
    n=${p%:*}; f=${p#*:}
    want "$n is taken" "$(pick $n)" 200
    want "state says $n" "$(now)" $n
    want "$n: the page is index.html plus the theme's files" "$(themed $f)" yes
done
for f in saira saira-italic chakra-500 chakra-600 chakra-700 urbanist cormorant jost; do
    curl -s -o "$T/f.woff" $U/fontes/$f.woff; want "the letters of the themes: $f" "$(cmp -s "$T/f.woff" web/fontes/$f.woff && echo same)" same
done
want "every letter file the styles ask for is there" "$(grep -oh 'url(/fontes/[^)]*)' web/tema-*.css | sort -u | sed 's/url(//;s/)//' | while read f; do [ "$(curl -s -o /dev/null -w '%{http_code}' $U$f)" = 200 ] || echo "$f"; done)" ""
for f in anime.js anime-1.png anime-2.png; do
    curl -s -o "$T/f" $U/cena/$f; want "the anime page's scene: $f" "$(cmp -s "$T/f" web/cena/$f && echo same)" same
done
want "another file of the scene is not" "$(curl -s -o /dev/null -w '%{http_code}' $U/cena/../index.html --path-as-is)" 404
want "another file there is not" "$(curl -s -o /dev/null -w '%{http_code}' $U/fontes/x.woff)" 404
want "an unknown name is refused" "$(pick ../x)" 409
want "no name is refused" "$(pick '')" 409
want "and ruby stays" "$(now)" ruby
kill $APP; wait $APP 2>/dev/null; start
want "ruby after a restart" "$(now)" ruby
want "back to classic" "$(pick classic)" 200
want "classic again" "$(themed classico)" yes
kill $APP; wait $APP 2>/dev/null; echo lixo > "$T/home/ps4dm/theme.txt"; start
want "a damaged file means classic" "$(now)" classic
kill $APP; wait $APP 2>/dev/null; echo glass > "$T/home/ps4dm/theme.txt"; start
want "a saved glass means anime" "$(now)" anime
kill $APP; wait $APP 2>/dev/null; echo neon > "$T/home/ps4dm/theme.txt"; start
want "glass is no more" "$(pick glass)" 409
want "the removed neon theme means classic" "$(now)" classic
want "neon is refused" "$(pick neon)" 409
[ $FAIL = 0 ] && echo "theme_e2e: all passed" || { echo "theme_e2e: FAILED"; tail -20 "$T/app.log"; }
exit $FAIL
