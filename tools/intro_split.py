#!/usr/bin/env python3
"""intro_split.py <in.bin> <out.bin> [parts]: a theme's intro ("PSDMINT3", tools/intro_pack3.c) with its frames dealt in turn to
4 streams ("PSDMINT4"), so the console unpacks 4 at the same time (src/intro.c). The pictures are the same: a tile never needs another frame.
Header, u32: width, height, frames, fps, tile, pcm bytes, parts, most tiles in a frame after the first; then the lengths of the
streams: the picture's parts, then pt's, en's, tr's."""
import struct
import sys
import zlib

src, dst = sys.argv[1:3]
K = int(sys.argv[3]) if len(sys.argv) > 3 else 4
d = open(src, "rb").read()
if d[:8] != b"PSDMINT3":
    sys.exit("intro_split.py: not a PSDMINT3 file")
w, h, n, fps, T, pcm, *lens = struct.unpack("<10I", d[8:48])
tx, at, out, counts = (w + T - 1) // T, 48, [], [0] * 4 * n
for s, size in enumerate(lens):
    raw, k = zlib.decompress(d[at:at + size], -15), 0
    at += size
    parts = [zlib.compressobj(9, zlib.DEFLATED, -15, 9) for _ in range(K)]
    data = [[] for _ in range(K)]
    for f in range(n):
        a = k
        c = struct.unpack_from("<H", raw, k)[0]
        k += 2
        for _ in range(c):
            i = struct.unpack_from("<H", raw, k)[0]
            k += 2 + min(T, w - i % tx * T) * min(T, h - i // tx * T) * 3
        counts[s * n + f] = c
        data[f % K].append(parts[f % K].compress(raw[a:k]))
    if k != len(raw):
        sys.exit("intro_split.py: the stream does not end with its last frame")
    out += [b"".join(data[p]) + parts[p].flush() for p in range(K)]
most = max(counts[f] + max(counts[s * n + f] for s in (1, 2, 3)) for f in range(1, n))
open(dst, "wb").write(b"PSDMINT4" + struct.pack("<8I", w, h, n, fps, T, pcm, K, most) +
                      struct.pack(f"<{4 * K}I", *map(len, out)) + b"".join(out) + d[at:])
print(f"{dst}: {K} parts, {most} tiles at most, {len(d)} -> {sum(map(len, out)) + 40 + 16 * K + len(d) - at} bytes")
