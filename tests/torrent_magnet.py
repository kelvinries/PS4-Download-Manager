"""The page's .torrent -> magnet code (web/index.html, between TORRENT-BEGIN and TORRENT-END) must give the info hash
of the file's own "info" dictionary. Needs node.   python3 -I tests/torrent_magnet.py"""
import hashlib, os, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
page = open(os.path.join(here, "..", "web", "index.html"), encoding="utf-8").read()
js = page[page.index("// TORRENT-BEGIN"):page.index("// TORRENT-END")]

def benc(o):
    if isinstance(o, int): return b"i%de" % o
    if isinstance(o, bytes): return b"%d:" % len(o) + o
    if isinstance(o, list): return b"l" + b"".join(benc(x) for x in o) + b"e"
    return b"d" + b"".join(benc(k.encode()) + benc(v) for k, v in sorted(o.items())) + b"e"

info = {"name": "Ubuntu ç test".encode(), "length": 123456, "piece length": 16384, "pieces": os.urandom(160)}
torrent = {"announce": b"http://tr.example/a", "announce-list": [[b"http://tr.example/a"], [b"udp://t2.example:80"]], "info": info}
bad = 0
with tempfile.TemporaryDirectory() as d:
    open(d + "/t.torrent", "wb").write(benc(torrent))
    open(d + "/bad.torrent", "wb").write(b"this is not bencode")
    open(d + "/run.js", "w").write(js + """
const fs = require('fs'), dir = process.argv[2];
console.log(torrentToMagnet(new Uint8Array(fs.readFileSync(dir + '/t.torrent'))));
try { torrentToMagnet(new Uint8Array(fs.readFileSync(dir + '/bad.torrent'))); console.log('NOERROR'); } catch (e) { console.log('ERR ' + e.message); }
""")
    out = subprocess.run(["node", d + "/run.js", d], capture_output=True, text=True).stdout.split("\n")
want = "magnet:?xt=urn:btih:" + hashlib.sha1(benc(info)).hexdigest()
for name, ok in (("info hash", out[0].startswith(want)), ("name and trackers", "&dn=Ubuntu%20%C3%A7%20test" in out[0] and out[0].count("&tr=") == 2),
                 ("a bad file is refused", out[1] == "ERR bad torrent")):
    print(("  ok: " if ok else "  FAIL: ") + name)
    bad += not ok
print("torrent_magnet: " + ("all passed" if not bad else "FAILED"))
sys.exit(1 if bad else 0)
