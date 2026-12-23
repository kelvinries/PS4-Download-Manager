#!/usr/bin/env python3
"""Pack an intro animation into assets/intro_<language>.bin.

Usage: make_intro.py <frames.raw> <width> <height> <fps> <audio.raw> <out.bin> [noise]
noise: a tile whose values all stay within this of what is on the screen counts as unchanged (default 0). 2 for frames
from a browser: it dithers the gradients anew in every frame, 28.9 MB instead of a few.
frames.raw: the frames one after the other, BGRA (ffmpeg -f rawvideo -pix_fmt bgra), the size the app draws them at
before doubling them to 1920x1080 (960x540). audio.raw: 48000 Hz, stereo, signed 16-bit little endian
(ffmpeg -ar 48000 -ac 2 -f s16le).

intro.bin: "PSDMINT2", then little-endian u32: width, height, frames, fps, video bytes, audio bytes (pcm bytes before
compression), tile size; then the video as one raw deflate stream: per frame a u16 count of the tiles (TxT pixels; the
last row/column may be smaller) that changed from the frame before (all of them in the first), then for each its u16
index (row by row) and its pixels, BGRA -- about a tenth of each picture changes, so the PS4 decodes and draws a tenth;
then the audio as one raw deflate stream.
"""
import struct
import sys
import zlib


def deflate(data):
    c = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    return c.compress(data) + c.flush()


def main():
    if len(sys.argv) not in (7, 8):
        sys.exit(__doc__)
    frames, w, h, fps, audio, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4]), sys.argv[5], sys.argv[6]
    noise = int(sys.argv[7]) if len(sys.argv) == 8 else 0
    raw = open(frames, "rb")  # read one frame at a time: 1080p frames are 8 MB each
    T = 16
    fs = w * h * 4
    import os
    n = os.path.getsize(frames) // fs
    tx, ty = (w + T - 1) // T, (h + T - 1) // T
    c = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
    video = b""
    prev = None
    most = 0
    for i in range(n):
        f = bytearray(raw.read(fs))
        tiles = []
        changed = 0
        for j in range(ty):
            for k in range(tx):
                x0, y0 = k * T, j * T
                tw, th = min(T, w - x0), min(T, h - y0)
                rows = [f[((y0 + y) * w + x0) * 4:((y0 + y) * w + x0 + tw) * 4] for y in range(th)]
                if prev is not None and all(prev[((y0 + y) * w + x0) * 4:((y0 + y) * w + x0 + tw) * 4] == rows[y] for y in range(th)):
                    continue
                if prev is not None and noise:
                    was = [prev[((y0 + y) * w + x0) * 4:((y0 + y) * w + x0 + tw) * 4] for y in range(th)]
                    if all(abs(p - q) <= noise for r, s in zip(rows, was) for p, q in zip(r, s)):
                        for y in range(th):  # what stays on the screen is the old tile: the next frame compares with it
                            f[((y0 + y) * w + x0) * 4:((y0 + y) * w + x0 + tw) * 4] = was[y]
                        continue
                changed += 1
                tiles.append(struct.pack("<H", j * tx + k) + b"".join(rows))
        video += c.compress(struct.pack("<H", len(tiles)) + b"".join(tiles))
        prev = f
        most = max(most, changed) if i else 0
    video += c.flush()
    pcm = open(audio, "rb").read()
    audio_z = deflate(pcm)
    with open(out, "wb") as o:
        o.write(b"PSDMINT2")
        o.write(struct.pack("<7I", w, h, n, fps, len(video), len(pcm), T))
        o.write(video)
        o.write(audio_z)
    print(f"{out}: {n} frames in {T}x{T} tiles, {w}x{h} at {fps} fps, at most {most} tiles change, video {len(video)} bytes, audio {len(pcm)} -> {len(audio_z)} bytes")


if __name__ == "__main__":
    main()
