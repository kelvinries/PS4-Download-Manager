#!/usr/bin/env python3
"""Makes test archives for tests/arc_e2e.sh: 7z (a small writer of our own, as 7-Zip is not at hand), tar, gz, xz.
   python3 tests/mkarchives.py OUTDIR SRCDIR"""
import gzip, hashlib, io, lzma, os, random, struct, subprocess, sys, tarfile, zlib

out, src = sys.argv[1], sys.argv[2]

# ------------------------------------------------------------------ 7z writer
def num(n):
    if n < 0x80: return bytes([n])
    for extra in range(1, 9):
        if n < (1 << (7 * (extra + 1))) or extra == 8:
            if extra == 8:
                return b"\xff" + n.to_bytes(8, "little")
            first = (0xFF << (8 - extra)) & 0xFF
            high = n >> (8 * extra)
            return bytes([first | high]) + (n & ((1 << (8 * extra)) - 1)).to_bytes(extra, "little")
def crc(d): return zlib.crc32(d) & 0xFFFFFFFF
def bits(v):
    out = bytearray(); b = 0; m = 0x80
    for x in v:
        if x: b |= m
        m >>= 1
        if not m: out.append(b); b = 0; m = 0x80
    if m != 0x80: out.append(b)
    return bytes(out)

def raw_lzma2(d, preset=5): return lzma.compress(d, lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA2, "preset": preset, "dict_size": 1 << 22}])
def raw_lzma1(d):
    return lzma.compress(d, lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA1, "lc": 3, "lp": 0, "pb": 2, "dict_size": 1 << 22}])
def prefilter(d, fid, **kw):
    enc = lzma.compress(d, lzma.FORMAT_RAW, filters=[dict(id=fid, **kw), {"id": lzma.FILTER_LZMA2, "preset": 0, "dict_size": 1 << 22}])
    return lzma.decompress(enc, lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA2, "dict_size": 1 << 22}])
def sevenz_key(pw, salt, cycles):
    pwb = pw.encode("utf-16-le")
    if cycles == 0x3F: return (salt + pwb).ljust(32, b"\0")[:32]
    h = hashlib.sha256()
    for i in range(1 << cycles):
        h.update(salt + pwb + i.to_bytes(8, "little"))
    return h.digest()
def aes_enc(key, iv, d):
    d = d + b"\0" * (-len(d) % 16)
    return subprocess.run(["openssl", "enc", "-aes-256-cbc", "-K", key.hex(), "-iv", iv.hex(), "-nopad"], input=d, capture_output=True, check=True).stdout

class Folder:
    pass

def make_folder(data, method, pw=None, cycles=10):
    """returns (coders in 7z order, [out sizes], packed bytes, folder crc)"""
    f = Folder(); f.crc = crc(data); f.usize = len(data)
    chain = []  # in encode order: (id, props, outsize); decode order is the reverse
    cur = data
    for step in method.split("+"):
        if step == "copy": chain.append((b"\x00", b"", len(cur)))
        elif step == "lzma": cur = raw_lzma1(cur); chain.append((b"\x03\x01\x01", bytes([0x5D]) + (1 << 22).to_bytes(4, "little"), None))
        elif step == "lzma2": cur = raw_lzma2(cur); chain.append((b"\x21", bytes([20]), None))  # 2<<(20/2+11)... dict prop 20 = 4 MB... set below
        elif step == "deflate":
            c = zlib.compressobj(6, zlib.DEFLATED, -15); cur = c.compress(cur) + c.flush(); chain.append((b"\x04\x01\x08", b"", None))
        elif step == "bcj": cur = prefilter(cur, lzma.FILTER_X86); chain.append((b"\x03\x03\x01\x03", b"", len(cur)))
        elif step == "bcjnew": cur = prefilter(cur, lzma.FILTER_X86); chain.append((b"\x04", b"", len(cur)))
        elif step == "arm": cur = prefilter(cur, lzma.FILTER_ARM); chain.append((b"\x03\x03\x05\x01", b"", len(cur)))
        elif step == "delta": cur = prefilter(cur, lzma.FILTER_DELTA, dist=4); chain.append((b"\x03", bytes([3]), len(cur)))
        elif step == "aes":
            salt = os.urandom(8); iv = os.urandom(16)
            key = sevenz_key(pw, salt, cycles)
            enc = aes_enc(key, iv, cur)
            props = bytes([cycles | 0xC0, (7 << 4) | 15]) + salt + iv
            chain.append((b"\x06\xf1\x07\x01", props, len(cur))); cur = enc
        else: raise SystemExit("unknown step " + step)
    # out sizes: size of what each coder outputs in the decode direction = the data it was given when encoding
    sizes = []; d = data; tmp = data
    # recompute: walk the chain in encode order, the input of coder k is the output of decoder k
    ins = []; cur2 = data
    for step in method.split("+"):
        ins.append(len(cur2))
        if step in ("lzma",): cur2 = raw_lzma1(cur2)
        elif step == "lzma2": cur2 = raw_lzma2(cur2)
        elif step == "deflate":
            c = zlib.compressobj(6, zlib.DEFLATED, -15); cur2 = c.compress(cur2) + c.flush()
        elif step in ("bcj", "bcjnew"): cur2 = prefilter(cur2, lzma.FILTER_X86)
        elif step == "arm": cur2 = prefilter(cur2, lzma.FILTER_ARM)
        elif step == "delta": cur2 = prefilter(cur2, lzma.FILTER_DELTA, dist=4)
        elif step == "aes": cur2 = cur2 + b"\0" * (-len(cur2) % 16) if False else cur2
    f.packed = cur
    # decode order = reverse of encode order; coder 0 = the last decoder (final output)
    f.coders = [(cid, props) for (cid, props, _s) in chain]   # the first one made is the last to unpack: coder 0 gives the final data
    f.outs = list(ins)
    return f

def folder_bytes(f):
    b = bytearray(num(len(f.coders)))
    for cid, props in f.coders:
        flag = len(cid) | (0x20 if props else 0)
        b.append(flag); b += cid
        if props: b += num(len(props)) + props
    for i in range(len(f.coders) - 1):
        b += num(i) + num(i + 1)  # input i is fed by the output of coder i+1
    return bytes(b)

def write7z(path, entries, method="lzma", solid=True, pw=None, header="plain", header_pw=False, cycles=10, symlinks=()):
    """entries: list of (name, bytes or None for a directory)"""
    streams = [(n, d) for n, d in entries if d]           # files with data
    empties = [(n, d) for n, d in entries if not d]      # directories and empty files
    order = streams + empties
    folders = []
    if solid and streams:
        folders.append((make_folder(b"".join(d for _n, d in streams), method, pw, cycles), [len(d) for _n, d in streams], [crc(d) for _n, d in streams]))
    else:
        for n, d in streams: folders.append((make_folder(d, method, pw, cycles), [len(d)], [crc(d)]))
    body = bytearray()
    for f, _s, _c in folders: body += f.packed
    def streams_info(folders, pack_pos=0, substreams=True, folder_crc=False):
        b = bytearray()
        b += b"\x06" + num(pack_pos) + num(len(folders)) + b"\x09" + b"".join(num(len(f.packed)) for f, *_ in folders) + b"\x00"
        b += b"\x07\x0b" + num(len(folders)) + b"\x00" + b"".join(folder_bytes(f) for f, *_ in folders)
        b += b"\x0c" + b"".join(num(s) for f, *_ in folders for s in f.outs)
        if folder_crc: b += b"\x0a\x01" + b"".join(struct.pack("<I", f.crc) for f, *_ in folders)
        b += b"\x00"
        if substreams:
            b += b"\x08\x0d" + b"".join(num(len(sz)) for _f, sz, _c in folders)
            sizes = b"".join(num(s) for _f, sz, _c in folders for s in sz[:-1])
            if sizes: b += b"\x09" + sizes
            need = [c for _f, sz, cs in folders if len(sz) != 1 for c in cs]
            need += [c for _f, sz, cs in folders if len(sz) == 1 for c in cs]
            b += b"\x0a\x01" + b"".join(struct.pack("<I", c) for c in need) if need else b""
            b += b"\x00"
        b += b"\x00"
        return bytes(b)
    h = bytearray(b"\x01")
    if folders:
        h += b"\x04" + streams_info(folders)
    h += b"\x05" + num(len(order))
    empty_stream = [1 if not d else 0 for _n, d in order]
    if any(empty_stream):
        v = bits(empty_stream); h += b"\x0e" + num(len(v)) + v
        ef = [1 if (not d and not n.endswith("/")) else 0 for n, d in order if not d]
        if any(ef): v = bits(ef); h += b"\x0f" + num(len(v)) + v
    names = b"\x00" + b"".join(n.rstrip("/").encode("utf-16-le") + b"\0\0" for n, _d in order)
    h += b"\x11" + num(len(names)) + names
    attrs = bytearray(b"\x01\x00")
    for n, d in order:
        a = 0x10 if n.endswith("/") else 0x20
        if n in symlinks: a = 0x20 | 0x8000 | (0o120777 << 16)
        attrs += struct.pack("<I", a)
    h += b"\x15" + num(len(attrs)) + bytes(attrs)
    h += b"\x00\x00"
    hdr = bytes(h)
    if header != "plain":
        hf = make_folder(hdr, "lzma", pw if header_pw else None, cycles) if not header_pw else make_folder(hdr, "lzma+aes", pw, cycles)
        pos = len(body); body += hf.packed
        e = b"\x17" + streams_info([(hf, [len(hdr)], [crc(hdr)])], pack_pos=pos, substreams=False, folder_crc=True)
        hdr = e
    start = struct.pack("<QQI", len(body), len(hdr), crc(hdr))
    sig = b"7z\xbc\xaf\x27\x1c\x00\x04" + struct.pack("<I", crc(start)) + start
    open(path, "wb").write(sig + bytes(body) + hdr)

# ------------------------------------------------------------------ the sample tree
def tree(root):
    ent = []
    for r, ds, fs in os.walk(root):
        ds.sort(); fs.sort()
        for d in ds: ent.append((os.path.relpath(os.path.join(r, d), root) + "/", None))
        for f in fs:
            p = os.path.join(r, f); ent.append((os.path.relpath(p, root), open(p, "rb").read()))
    return ent
ent = tree(src)
os.makedirs(out, exist_ok=True)
w = lambda n: os.path.join(out, n)
write7z(w("lzma_solid.7z"), ent, "lzma", True)
write7z(w("lzma2_enc_header.7z"), ent, "lzma2", True, header="encoded")
write7z(w("lzma_nosolid.7z"), ent, "lzma", False)
write7z(w("copy.7z"), ent, "copy", True)
write7z(w("deflate.7z"), ent, "deflate", True)
exe = [("prog.exe", open(src + "/exe.bin", "rb").read()), ("delta.dat", open(src + "/random.bin", "rb").read()[:200000])]
write7z(w("bcj.7z"), exe[:1], "bcj+lzma", False)
write7z(w("bcjnew.7z"), exe[:1], "bcjnew+lzma2", False)
write7z(w("delta.7z"), exe[1:], "delta+lzma2", False)
write7z(w("arm.7z"), exe[:1], "arm+lzma", False)
write7z(w("aes.7z"), ent, "lzma2+aes", True, pw="segredo", cycles=12)
write7z(w("aes_nosolid.7z"), ent, "lzma+aes", False, pw="sécrèt ✓", cycles=10)
write7z(w("aes_header.7z"), ent, "lzma2+aes", True, pw="segredo", header="encoded", header_pw=True, cycles=19)
write7z(w("copy_aes.7z"), ent[:3], "copy+aes", False, pw="segredo", cycles=10)
write7z(w("symlink.7z"), ent + [("link-to-x", b"/etc/passwd")], "lzma", True, symlinks=("link-to-x",))
write7z(w("evil.7z"), [("../escape.txt", b"no"), ("ok.txt", b"fine")], "lzma", True)
write7z(w("empty.7z"), [], "lzma", True)
write7z(w("onlyempty.7z"), [("a/", None), ("a/vazio.txt", b"")], "lzma", True)
# cut in parts and damaged
d = open(w("lzma_solid.7z"), "rb").read()
for i in range(0, 3):
    pass
sz = len(d) // 3 + 1
for i in range(3): open(w("parts.7z.%03d" % (i + 1)), "wb").write(d[i * sz:(i + 1) * sz])
open(w("cut.7z"), "wb").write(d[:len(d) // 2])
bad = bytearray(d); bad[40] ^= 0xFF; bad[60] ^= 0x55; open(w("flip.7z"), "wb").write(bytes(bad))

# ------------------------------------------------------------------ tar family
def mktar(name, fmt, files=None, **kw):
    with tarfile.open(w(name), "w", format=fmt, **kw) as t:
        t.add(src, arcname="proj")
        for n, d in (files or []):
            ti = tarfile.TarInfo(n); ti.size = len(d); t.addfile(ti, io.BytesIO(d))
mktar("ustar.tar", tarfile.USTAR_FORMAT)
longdir = "d" * 60 + "/" + "e" * 60 + "/" + "f" * 60
mktar("gnu.tar", tarfile.GNU_FORMAT, [(longdir + "/long-name.txt", b"long name via gnu extension\n")])
mktar("pax.tar", tarfile.PAX_FORMAT, [(longdir + "/pax-ação.txt", "unicode and long via pax\n".encode())])
raw_tar = open(w("pax.tar"), "rb").read()
with gzip.open(w("pax.tar.gz"), "wb") as f:  # closed before pax.tgz copies it (Python 3.12 keeps it open)
    f.write(raw_tar)
open(w("pax.tgz"), "wb").write(open(w("pax.tar.gz"), "rb").read())
for chk, nm in ((lzma.CHECK_CRC64, "crc64"), (lzma.CHECK_CRC32, "crc32"), (lzma.CHECK_NONE, "none")):
    open(w("pax_%s.tar.xz" % nm), "wb").write(lzma.compress(raw_tar, lzma.FORMAT_XZ, check=chk, preset=3))
half = len(raw_tar) // 2
open(w("multi.tar.xz"), "wb").write(lzma.compress(raw_tar[:half], lzma.FORMAT_XZ) + lzma.compress(raw_tar[half:], lzma.FORMAT_XZ))
open(w("pax.txz"), "wb").write(open(w("pax_crc64.tar.xz"), "rb").read())
g = bytearray(open(w("pax.tar.gz"), "rb").read()); g[len(g) // 2] ^= 0x40; open(w("flip.tar.gz"), "wb").write(bytes(g))
open(w("cut.tar.gz"), "wb").write(open(w("pax.tar.gz"), "rb").read()[:200000])
x = open(w("pax_crc64.tar.xz"), "rb").read(); open(w("cut.tar.xz"), "wb").write(x[:len(x) // 2])
x = bytearray(x); x[len(x) // 2] ^= 0x10; open(w("flip.tar.xz"), "wb").write(bytes(x))
data = open(src + "/text.txt", "rb").read()
gzip.open(w("single.txt.gz"), "wb").write(data)
open(w("single.txt.xz"), "wb").write(lzma.compress(data))
with tarfile.open(w("evil.tar"), "w", format=tarfile.USTAR_FORMAT) as t:
    for n, d in (("../escape.txt", b"no"), ("/abs/olute.txt", b"abs"), ("ok.txt", b"fine")):
        ti = tarfile.TarInfo(n); ti.size = len(d); t.addfile(ti, io.BytesIO(d))
with tarfile.open(w("links.tar"), "w", format=tarfile.USTAR_FORMAT) as t:
    ti = tarfile.TarInfo("real.txt"); ti.size = 4; t.addfile(ti, io.BytesIO(b"real"))
    ti = tarfile.TarInfo("sym"); ti.type = tarfile.SYMTYPE; ti.linkname = "/etc/passwd"; t.addfile(ti)
    ti = tarfile.TarInfo("hard"); ti.type = tarfile.LNKTYPE; ti.linkname = "real.txt"; t.addfile(ti)
    ti = tarfile.TarInfo("after.txt"); ti.size = 5; t.addfile(ti, io.BytesIO(b"after"))
open(w("notarchive.bin"), "wb").write(os.urandom(5000))
open(w("cut.tar"), "wb").write(open(w("ustar.tar"), "rb").read()[:300000])
print("made", len(os.listdir(out)), "archives")

# ------------------------------------------------------------------ RAR5, stored only (a real compressor is not at hand): volumes and the container
def rv(n):
    o = bytearray()
    while True:
        b = n & 0x7F; n >>= 7
        if n: o.append(b | 0x80)
        else: o.append(b); return bytes(o)
def rblock(btype, flags, body, extra=b"", data_size=None):
    h = rv(btype) + rv(flags | (1 if extra else 0) | (2 if data_size is not None else 0))
    if extra: h += rv(len(extra))
    if data_size is not None: h += rv(data_size)
    h += body + extra
    h = rv(len(h)) + h
    return struct.pack("<I", zlib.crc32(h) & 0xFFFFFFFF) + h
def rar5_literals(data):
    """a RAR5 stream of literals only: every byte has an 8-bit code, so the codes are the bytes themselves"""
    lens = [8] * 256 + [0] * (306 - 256 + 64 + 16 + 44)
    bits = "".join(("0001" if i in (0, 8) else "0000") for i in range(20))
    bits += "".join("1" if l == 8 else "0" for l in lens)
    o = bytearray(); step = 50000
    for p in range(0, max(len(data), 1), step):
        part = data[p:p + step]; first = p == 0
        b = (bits if first else "") + "".join("{:08b}".format(x) for x in part)
        n = (len(b) + 7) // 8; used = (len(b) - 1) % 8
        body = int(b.ljust(n * 8, "0"), 2).to_bytes(n, "big")
        fl = used | (2 << 3) | (0x80 if first else 0) | (0x40 if p + step >= len(data) else 0)
        sz = n.to_bytes(3, "little")
        o += bytes([fl, 0x5A ^ fl ^ sz[0] ^ sz[1] ^ sz[2]]) + sz + body
    return bytes(o)
def rar5_stored(prefix, files, volsize, pw=None, fpw=None, fsalt_each=False, fcont=False, unk="", comp=False):
    """files: [(name, bytes)]; the data is stored and cut over volumes of about volsize
    unk: "all" writes the "unpacked size unknown" flag in every volume, "first" in all but the last; comp: files are
    compressed (literals only) first"""
    plain = dict(files)
    if comp: files = [(n, rar5_literals(d)) for n, d in files]
    vols = [[]]; room = volsize
    items = []
    for name, data in files:
        pos = 0; first = True
        while pos < len(data) or (first and not data):
            take = min(room, len(data) - pos) if data else 0
            last = pos + take >= len(data)
            items.append((name, data, pos, take, first, last)); first = False
            pos += take; room -= take
            if not last: vols.append([]); room = volsize
            if not data: break
        if room <= 0 and name != files[-1][0]:
            vols.append([]); room = volsize
    # assemble volumes
    out = []
    for vi in range(len(vols) + 0):
        out.append(bytearray())
    # distribute items into volumes in order
    vi = 0; room = volsize
    vol_items = [[] for _ in range(len(vols))]
    idx = 0
    cur = 0; room = volsize
    for it in items:
        name, data, pos, take, first, last = it
        vol_items[cur].append(it)
        room -= take
        if not last: cur += 1; room = volsize
    nvol = cur + 1
    names = []
    fsalts = {}; fivs = {}; fcts = {}
    for v in range(nvol):
        b = bytearray(b"Rar!\x1a\x07\x01\x00")
        wrap = lambda blk: blk
        if pw:  # header encryption: every block after the encryption header is IV + AES-256-CBC
            import hashlib
            salt = os.urandom(16); lg2 = 10
            key = hashlib.pbkdf2_hmac("sha256", pw.encode(), salt, 1 << lg2, 32)
            pc = hashlib.pbkdf2_hmac("sha256", pw.encode(), salt, (1 << lg2) + 32, 32)
            fold = bytearray(8)
            for i in range(32): fold[i % 8] ^= pc[i]
            chk = bytes(fold) + hashlib.sha256(bytes(fold)).digest()[:4]
            b += rblock(4, 0, rv(0) + rv(1) + bytes([lg2]) + salt + chk)
            def wrap(blk, key=key):
                iv = os.urandom(16); blk = blk + b"\0" * (-len(blk) % 16)
                return iv + aes_enc(key, iv, blk)
        af = 0x1 | (0x2 if v else 0)
        b += wrap(rblock(1, 0, rv(af) + (rv(v) if v else b"")))
        for name, data, pos, take, first, last in vol_items[v]:
            hflags = (0 if first else 0x8) | (0 if last else 0x10)
            ff = 0x4
            nm = name.encode()
            piece = data[pos:pos + take]
            extra = b""
            if fpw:  # the file's data is encrypted on its own (not the headers): every piece has its own IV (and maybe its own salt)
                import hashlib
                if first or fsalt_each or name not in fsalts: fsalts[name] = os.urandom(16)
                fsalt = fsalts[name]; flg2 = 10
                fkey = hashlib.pbkdf2_hmac("sha256", fpw.encode(), fsalt, 1 << flg2, 32)
                fpc = hashlib.pbkdf2_hmac("sha256", fpw.encode(), fsalt, (1 << flg2) + 32, 32)
                ffold = bytearray(8)
                for i in range(32): ffold[i % 8] ^= fpc[i]
                fchk = bytes(ffold) + hashlib.sha256(bytes(ffold)).digest()[:4]
                if fcont:  # one CBC stream for the whole file, cut anywhere: a block can run over into the next volume
                    if first: fivs[name] = os.urandom(16); fcts[name] = aes_enc(fkey, fivs[name], data + b"\0" * (-len(data) % 16)) if data else b""
                    fiv = fivs[name]
                    piece = fcts[name][pos:pos + take] if not last else fcts[name][pos:]
                else:
                    fiv = os.urandom(16)
                    piece = aes_enc(fkey, fiv, piece + b"\0" * (-len(piece) % 16)) if piece else piece
                rec = rv(1) + rv(0) + rv(1) + bytes([flg2]) + fsalt + fiv + fchk
                extra = rv(len(rec)) + rec
            # as the real program writes it: the header of a piece that goes on in the next volume holds the checksum of that
            # piece's packed data, and only the last piece's header holds the checksum of the whole file
            crc = zlib.crc32(plain[name] if last else piece) & 0xFFFFFFFF
            u = unk == "all" or (unk == "first" and not last)
            if u: ff |= 8
            body = rv(ff) + rv(0 if u else len(plain[name])) + rv(0x20) + struct.pack("<I", crc) + rv(0x80 if comp else 0) + rv(1) + rv(len(nm)) + nm
            b += wrap(rblock(2, hflags, body, extra=extra, data_size=len(piece))) + piece
        b += wrap(rblock(5, 0, rv(0x1 if v < nvol - 1 else 0)))
        fn = "%s.part%d.rar" % (prefix, v + 1)
        open(w(fn), "wb").write(bytes(b)); names.append(fn)
    return names
rar5_stored("vol", [("a.bin", open(src + "/random.bin", "rb").read()[:700000]), ("sub/t.txt", open(src + "/text.txt", "rb").read()[:900000]), ("empty.txt", b""), ("last.txt", b"the end\n")], 400000)
rar5_stored("one", [("a.bin", open(src + "/random.bin", "rb").read()[:5000]), ("b/c.txt", b"hello rar\n")], 10**9)
rar5_stored("henc", [("a.bin", open(src + "/random.bin", "rb").read()[:5000]), ("b/c.txt", b"hello rar\n")], 10**9, pw="secret")
rar5_stored("hencv", [("a.bin", open(src + "/random.bin", "rb").read()[:700000]), ("last.txt", b"the end\n")], 400000, pw="secret")
rar5_stored("fencv", [("a.bin", open(src + "/random.bin", "rb").read()[:700000]), ("last.txt", b"the end\n")], 400000, fpw="secret")
rar5_stored("fencs", [("a.bin", open(src + "/random.bin", "rb").read()[:700000]), ("last.txt", b"the end\n")], 400000, fpw="secret", fsalt_each=True)
rar5_stored("fenco", [("a.bin", open(src + "/random.bin", "rb").read()[:700000]), ("last.txt", b"the end\n")], 399999, fpw="secret", fcont=True)
# as WinRAR writes it: one CBC stream cut at a multiple of 16 (400000), the same IV copied into every piece (0.16.58)
rar5_stored("fencw", [("a.bin", open(src + "/random.bin", "rb").read()[:700000]), ("last.txt", b"the end\n")], 400000, fpw="secret", fcont=True)
# the unpacked size is not in the headers (0.16.59, report 26): in every volume, or in all but the last
two = [("a.bin", open(src + "/random.bin", "rb").read()[:700000]), ("last.txt", b"the end\n")]
for k, u in (("all", "all"), ("first", "first")):
    rar5_stored("unk" + k, two, 400000, unk=u)
    rar5_stored("unkc" + k, two, 400000, unk=u, comp=True)
    rar5_stored("unke" + k, two, 400000, fpw="secret", fcont=True, unk=u)
    rar5_stored("unko" + k, two, 399999, fpw="secret", fcont=True, unk=u)
    rar5_stored("unkx" + k, two, 400000, fpw="secret", fcont=True, unk=u, comp=True)
rar5_stored("litc", two, 400000, comp=True)

# ---- RAR 4 (the older format): stored files only, for walk4 ----
MARK4 = b"Rar!\x1a\x07\x00"
def r4_hdr(btype, flags, body):
    h = bytes([btype]) + struct.pack("<HH", flags, 7 + len(body)) + body
    return struct.pack("<H", zlib.crc32(h) & 0xFFFF) + h
def r4_main(flags): return r4_hdr(0x73, flags, struct.pack("<HI", 0, 0))  # HighPosAV, PosAV
def r4_endarc(nextvol): return r4_hdr(0x7b, 0x0001 if nextvol else 0, b"")
def r4_file(name, piece, full_unp, full_crc, flags, method=0x30, unpver=20):
    nm = name.encode()
    body = struct.pack("<II", len(piece) & 0xFFFFFFFF, full_unp & 0xFFFFFFFF)  # PACK (this piece), UNP (whole file)
    body += bytes([2]) + struct.pack("<I", full_crc) + struct.pack("<I", 0)    # HOST_OS, whole-file CRC, FTIME
    body += bytes([unpver, method]) + struct.pack("<H", len(nm)) + struct.pack("<I", 0x20) + nm  # UNP_VER, METHOD, NAME_SIZE, ATTR, name
    return r4_hdr(0x74, flags, body) + piece
def rar4_stored(prefix, files, volsize, naming="part", method=0x30, endarc=False):
    vols = [[]]; room = volsize                     # each item: (name, piece, first, last, whole)
    for fi, (name, data) in enumerate(files):
        pos = 0; first = True
        while True:
            take = min(room, len(data) - pos) if len(data) else 0
            last = pos + take >= len(data)
            vols[-1].append((name, data[pos:pos + take], first, last, data))
            pos += take; room -= take; first = False
            if last: break
            vols.append([]); room = volsize         # the rest of this file continues in a new volume
        if room <= 0 and fi != len(files) - 1:
            vols.append([]); room = volsize          # the next file starts in a new volume
    nvol = len(vols); names = []
    for v in range(nvol):
        b = bytearray(MARK4)
        mflags = 0 if nvol == 1 else (0x0001 | (0x0010 if naming == "part" else 0) | (0x0100 if v == 0 else 0))
        b += r4_main(mflags)
        for name, piece, first, last, whole in vols[v]:
            fflags = (0 if first else 0x01) | (0 if last else 0x02)
            b += r4_file(name, piece, len(whole), crc(whole if last else piece), fflags, method=method)
        if endarc: b += r4_endarc(v < nvol - 1)
        fn = "%s.rar" % prefix if nvol == 1 else \
             ("%s.part%d.rar" % (prefix, v + 1) if naming == "part" else
              ("%s.rar" % prefix if v == 0 else "%s.r%02d" % (prefix, v - 1)))
        open(w(fn), "wb").write(bytes(b)); names.append(fn)
    return names

rar4_stored("r4one", [("a.bin", open(src + "/random.bin", "rb").read()[:5000]), ("b/c.txt", b"hello rar\n")], 10**9)
r4set = [("a.bin", open(src + "/random.bin", "rb").read()[:700000]), ("sub/t.txt", open(src + "/text.txt", "rb").read()[:900000]), ("empty.txt", b""), ("last.txt", b"the end\n")]
rar4_stored("r4vol", r4set, 400000)
rar4_stored("r4old", r4set, 400000, naming="old")
rar4_stored("r4end", r4set, 400000, endarc=True)
rar4_stored("r4comp", [("a.bin", open(src + "/random.bin", "rb").read()[:5000])], 10**9, method=0x35)
rar4_stored("r4dir", [("one\\two\\c.txt", b"folders as WinRAR writes them\n")], 10**9)
