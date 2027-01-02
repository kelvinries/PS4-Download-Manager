#!/usr/bin/env python3
"""intro_espera.py <port>: serves this folder. /espera?<id> answers only after /pronto?<id>: a page that holds such a picture is not
photographed by Edge before it says that it is ready (the scenes of assets/intro-src/cena-*.html)."""
import http.server, sys, threading
ok = {}
lock = threading.Lock()
def ev(k):
    with lock: return ok.setdefault(k, threading.Event())
class H(http.server.SimpleHTTPRequestHandler):
    def do_GET(s):
        p, _, k = s.path.partition("?")
        if p in ("/espera", "/pronto"):
            ev(k).set() if p == "/pronto" else ev(k).wait(50)
            s.send_response(204); s.send_header("Content-Length", "0"); s.end_headers()
            return
        super().do_GET()
    def log_message(s, *a): pass
http.server.ThreadingHTTPServer(("0.0.0.0", int(sys.argv[1])), H).serve_forever()
