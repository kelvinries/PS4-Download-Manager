#!/usr/bin/env python3
"""Builds src/type_data.h: the outlines of the TV's letters (src/type.c draws them at any size), from the fonts in assets/fontes
(SIL Open Font License), and assets/fontes/letras.bin, the faces of EXTRA: those go in the package as a file, because the program
must stay small. Needs fontTools: PYTHONPATH=<folder with it> python3 tools/gen_outline.py"""
import re, struct
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools.pens.basePen import BasePen
# name in the program, file, weight, letters (None: all that the TV's text can have)
FACES = [("OUTFIT_200", "Outfit", 200, "0123456789-"), ("OUTFIT_300", "Outfit", 300, "%"), ("OUTFIT_400", "Outfit", 400, None), ("OUTFIT_500", "Outfit", 500, None), ("OUTFIT_600", "Outfit", 600, None),
         ("FIGTREE_500", "Figtree", 500, None), ("FIGTREE_600", "Figtree", 600, None), ("FIGTREE_700", "Figtree", 700, None),
         ("INTER_400", "Inter", 400, None), ("INTER_600", "Inter", 600, None), ("INTER_700", "Inter", 700, "PS4 DownloadManager0123456789%"),
         ("SAIRA_400", "SairaItalic", 400, None), ("SAIRA_500", "SairaItalic", 500, "0123456789.,/ KMGTBsdeof"), ("SAIRA_600", "SairaItalic", 600, None),
         ("SAIRA_700", "SairaItalic", 700, "PS4 DownloadManager0123456789%.,:h-"), ("SAIRA_800", "SairaItalic", 800, "0123456789"),
         ("CHAKRA_500", "ChakraPetch-Medium", 0, None), ("CHAKRA_600", "ChakraPetch-SemiBold", 0, None), ("CHAKRA_700", "ChakraPetch-Bold", 0, "0123456789%-")]
NUM = "0123456789"
EXTRA = [("URBANIST_200", "Urbanist", 200, NUM + "%"), ("URBANIST_500", "Urbanist", 500, None), ("URBANIST_600", "Urbanist", 600, None),
         ("CORMORANT_500", "Cormorant", 500, NUM + "%"), ("CORMORANT_600", "Cormorant", 600, None), ("JOST_400", "Jost", 400, None)]
src = open("src/font_data.h").read()
CPS = [int(v) for v in re.search(r"font_cp\[FONT_N\] = \{([^}]*)\}", src).group(1).split(",") if v.strip()]

class Pen(BasePen):
    def __init__(self, gs): super().__init__(gs); self.c = []
    def _moveTo(self, p): self.c.append([p])
    def _lineTo(self, p): self.c[-1].append((p, p))
    def _qCurveToOne(self, a, p): self.c[-1].append((a, p))
    def _closePath(self):
        c = self.c[-1]
        last = c[-1][1] if len(c) > 1 else c[0]
        if last != c[0]: c.append((c[0], c[0]))

out = ["/* Made by tools/gen_outline.py from assets/fontes (SIL Open Font License, see docs/THIRD_PARTY.md): the letters' outlines. */"]
faces, extra = [], []
for name, fn, w, chars in FACES + EXTRA:
    f = TTFont(f"assets/fontes/{fn}.ttf") if not w else instantiateVariableFont(TTFont(f"assets/fontes/{fn}.ttf"), {"wght": w, "opsz": 28} if fn == "Inter" else {"wght": w, "wdth": 110} if fn == "SairaItalic" else {"wght": w})
    cmap, gs, upm = f.getBestCmap(), f.getGlyphSet(), f["head"].unitsPerEm
    for tag in {"SairaItalic": ["tnum"], "Jost": ["tnum"], "Cormorant": ["lnum"]}.get(fn, []): # digits of one width, so a number that changes does not shake; as tall as the letters
        ft = f["GSUB"].table
        for i in {i for r in ft.FeatureList.FeatureRecord if r.FeatureTag == tag for i in r.Feature.LookupListIndex}:
            for st in ft.LookupList.Lookup[i].SubTable:
                st = getattr(st, "ExtSubTable", st)
                cmap = {cp: st.mapping.get(n, n) if 48 <= cp < 58 else n for cp, n in cmap.items()}
    data, gl = [], []
    for cp in sorted(set(map(ord, chars)) if chars else set(CPS)):
        if cp not in cmap: continue
        pen = Pen(gs); gs[cmap[cp]].draw(pen)
        at = len(data); data.append(len(pen.c))
        for c in pen.c:
            flat = all(a == p for a, p in c[1:]) # straight lines only: minus the count, one point each
            data += [(1 - len(c)) if flat else len(c) - 1, round(c[0][0]), round(c[0][1])]
            for a, p in c[1:]: data += [round(p[0]), round(p[1])] if flat else [round(a[0]), round(a[1]), round(p[0]), round(p[1])]
        gl.append((cp, round(gs[cmap[cp]].width), at))
    if (name, fn, w, chars) in EXTRA:
        extra.append((upm, gl, data))
        print(name, len(gl), "letters", len(data) * 2 + len(gl) * 8, "bytes, in letras.bin")
        continue
    out.append(f"static const short d_{name}[] = {{{','.join(map(str, data))}}};")
    out.append(f"static const tglyph_t g_{name}[] = {{{','.join('{%d,%d,%d}' % g for g in gl)}}};")
    faces.append(f"    {{ g_{name}, {len(gl)}, d_{name}, {upm} }},")
    print(name, len(gl), "letters", len(data) * 2 + len(gl) * 8, "bytes")
out.append("static const tface_t FACE[] = { /* the order of src/type.h */\n" + "\n".join(faces) + "\n};")
open("src/type_data.h", "w").write("\n".join(out) + "\n")
b = struct.pack("<8sI", b"PSDMLET1", len(extra)) + b"".join(struct.pack("<3I", u, len(g), len(d)) for u, g, d in extra)
for u, g, d in extra: b += b"".join(struct.pack("<HHI", *v) for v in g) + struct.pack(f"<{len(d)}h", *d) + b"\0" * (len(d) % 2 * 2)
open("assets/fontes/letras.bin", "wb").write(b)
print("letras.bin", len(b))
