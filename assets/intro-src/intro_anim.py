#!/usr/bin/env python3
"""The app's intro (Kelvin Ries), drawn from assets/pic1-src/intro_<language>.html: same icon, background and texts,
90 frames at 30 fps with the timing of the first one (23/12/2026), whose sound it keeps.

Usage: intro_anim.py <out dir> <pt|en|tr>  -- writes p0.html..p9.html, 9 frames each, one under the other (1920x9720), for a
headless browser's --screenshot; then ffmpeg cuts them into raw frames for tools/make_intro.py.
"""
import math
import os
import re
import shutil
import sys

here = os.path.dirname(os.path.abspath(__file__))
if len(sys.argv) != 3 or sys.argv[2] not in ("pt", "en", "tr"):
    sys.exit(__doc__)
LANG = sys.argv[2]
src = open(os.path.join(here, f"../pic1-src/intro_{LANG}.html"), encoding="utf-8").read()
SUB, LOAD, FOOT = (re.search(f'<div class="{c}">(.*?)</div>', src).group(1) for c in ("sub", "load", "foot"))
css = re.search(r"<style>(.*?)</style>", src, re.S).group(1)
css = css.replace("html,body{margin:0;width:1920px;height:1080px;", "html,body{margin:0;width:1920px;height:9720px;")
css = css.replace("body{", ".s{", 1) if css.startswith("body{") else css.replace("\nbody{", "\n.s{", 1)
css += """
.s{position:absolute;left:0;width:1920px;height:1080px;overflow:hidden;background:#060b1d}
.w{position:relative;width:220px;height:220px;margin:0 auto 4px}
.w img{position:absolute;left:0;top:0;width:220px;height:220px;border-radius:52px}
.g{mix-blend-mode:screen;box-shadow:none}
"""
SVG = """<svg width="0" height="0" style="position:absolute"><filter id="c" color-interpolation-filters="sRGB"><feColorMatrix values="0 0 0 0 0  0 1 0 0 0  0 0 1 0 0  0 0 0 1 0"/></filter>
<filter id="r" color-interpolation-filters="sRGB"><feColorMatrix values="1 0 0 0 .55  0 .5 0 0 .12  0 0 .15 0 0  0 0 0 1 0"/></filter></svg>"""


def clamp(x):
    return max(0.0, min(1.0, x))


def out(f, a, b):  # 0 at frame a, 1 at b, slowing down
    p = clamp((f - a) / (b - a))
    return 1 - (1 - p) ** 3


def scene(f, i):
    icon = 0 if f < 4 else 0.72 + 0.28 * out(f, 6, 15)
    k = 0 if f < 4 else 1 - out(f, 3, 11)  # the colour split closing
    dx = 26 * k
    p = clamp((f - 41) / 35)
    bar = 2 * p * p if p < 0.5 else 1 - 2 * (1 - p) ** 2
    load = clamp((f - 37) / 5) * (0.65 + 0.35 * math.cos(2 * math.pi * (f - 54) / 30)) if f < 84 else 1
    title, sub, track, foot = out(f, 16, 28), out(f, 27, 36), clamp((f - 33) / 6), clamp((f - 73) / 10)
    ghosts = ""
    if k > 0.01:
        ghosts = (f'<img class="g" src="icon0.png" style="filter:url(#c);opacity:{k:.3f};transform:translateX({-dx:.1f}px)">'
                  f'<img class="g" src="icon0.png" style="filter:url(#r);opacity:{k:.3f};transform:translateX({dx:.1f}px)">')
    return f"""<div class="s" style="top:{i * 1080}px"><div class="bg"></div><div class="grid"></div>
<div class="c"><div class="w"><img src="icon0.png" style="opacity:{icon:.3f};box-shadow:0 30px 90px rgba(79,140,255,.55),0 0 0 1px rgba(255,255,255,.12) inset">{ghosts}</div>
<h1 style="opacity:{title:.3f};transform:translateY({16 * (1 - title):.1f}px)">PS4 <span>Download Manager</span></h1>
<div class="sub" style="opacity:{sub:.3f};transform:translateY({10 * (1 - sub):.1f}px)">{SUB}</div>
<div class="bar" style="opacity:{track:.3f}"><i style="width:{bar * 100:.2f}%"></i></div><div class="load" style="opacity:{load:.3f}">{LOAD}</div></div>
<div class="line" style="opacity:{foot:.3f}"></div><div class="foot" style="opacity:{foot:.3f}">{FOOT}</div></div>"""


def main():
    d = sys.argv[1]
    os.makedirs(d, exist_ok=True)
    shutil.copy(os.path.join(here, "../icon0.png"), d)
    for n in range(10):
        body = "".join(scene(n * 9 + i, i) for i in range(9))
        open(os.path.join(d, f"p{n}.html"), "w", encoding="utf-8").write(
            f'<!DOCTYPE html><html lang="{LANG}"><head><meta charset="utf-8"><style>{css}</style></head><body>{SVG}{body}</body></html>')


if __name__ == "__main__":
    main()
