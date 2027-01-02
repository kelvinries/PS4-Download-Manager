#!/usr/bin/env python3
"""gen_cena.py: src/cena_data.h, the hills' line and the stars behind the tree of the Ruby theme (the recipe of
assets/intro-src/maquetes-tv/rubi-novo/gen2.py, so that the TV and the intro are the same picture)."""
import math
HY = 872
def hs(x, y): n = math.sin(x * 127.1 + y * 311.7) * 43758.5453; return n - math.floor(n)
def ns(x, y):
    X, Y = math.floor(x), math.floor(y); u, v = x - X, y - Y
    u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
    return (hs(X, Y) * (1 - u) + hs(X + 1, Y) * u) * (1 - v) + (hs(X, Y + 1) * (1 - u) + hs(X + 1, Y + 1) * u) * v
def fb(x, y):
    s, a = 0, .5
    for _ in range(5): s += a * ns(x, y); x, y, a = x * 2.03 + 17, y * 2.03 + 9, a * .5
    return s
hill = [round(HY - (HY - 26 - 60 * fb(x / 330, 2.2) - 26 * fb(x / 90, 7))) for x in range(1920)]
star = [(x, y) for y in range(int(HY * .7)) for x in range(1920) if hs(x, y) > .99965]
assert max(hill) < 256
open("src/cena_data.h", "w").write("/* Made by tools/gen_cena.py. Do not edit. */\nstatic const unsigned char HILL[1920] = {" + ",".join(map(str, hill)) + "};\nstatic const short STAR[][2] = {" + ",".join("{%d,%d}" % s for s in star) + "};\n")
print(len(star), "stars, hills", min(hill), max(hill))
