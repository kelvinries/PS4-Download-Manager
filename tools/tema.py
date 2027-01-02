"""tema.py <pagina.html> <tema.css> <saida.html>: a página com um segundo estilo no fim do <head> e, se houver, o .js de
mesmo nome no fim do <body> (teste de visual)."""
import os, sys
page, css, out = sys.argv[1:4]
s = open(page, encoding="utf-8").read()
if s.count("</head>") != 1 or s.count("</body>") != 1:
    sys.exit("tema.py: one </head> and one </body> expected")
s = s.replace("</head>", "<style>\n" + open(css, encoding="utf-8").read() + "</style>\n</head>")
js = os.path.splitext(css)[0] + ".js"
if os.path.exists(js):
    s = s.replace("</body>", "<script>\n" + open(js, encoding="utf-8").read() + "</script>\n</body>")
open(out, "w", encoding="utf-8").write(s)
