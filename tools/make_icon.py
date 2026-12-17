#!/usr/bin/env python3
"""Draws the app's tile icon (512x512, the PS4 package's sce_sys/icon0.png) into assets/icon0.png."""
from PIL import Image, ImageDraw
S = 512
SS = 4  # supersampling for smooth edges
big = S * SS
im = Image.new("RGB", (big, big))
px = im.load()
a, b = (76, 194, 255), (138, 107, 255)
for y in range(big):
    for x in range(big):
        t = (x + y) / (2 * (big - 1))
        px[x, y] = tuple(int(a[i] * (1 - t) + b[i] * t) for i in range(3))
d = ImageDraw.Draw(im)
w = (255, 255, 255)
u = big / 512
cx = 256 * u
d.rounded_rectangle([cx - 24 * u, 92 * u, cx + 24 * u, 270 * u], radius=10 * u, fill=w)       # stem
d.polygon([(118 * u, 250 * u), (394 * u, 250 * u), (256 * u, 392 * u)], fill=w)               # head
d.rounded_rectangle([108 * u, 420 * u, 404 * u, 452 * u], radius=16 * u, fill=w)              # tray
im = im.resize((S, S), Image.LANCZOS)
im.save("assets/icon0.png", optimize=True)
print("assets/icon0.png", im.size)
