"""Fixtures for test_x509: signatures and certificate chains made by OpenSSL (the cryptography package), with the answer
each must get. Writes cases.txt and roots.pem into the folder given.   python3 -I tests/gen_x509.py DIR"""
import datetime, hashlib, os, random, sys
from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec, padding, rsa
from cryptography.x509.oid import NameOID

out = sys.argv[1]
random.seed(11)
lines = []
H = {"sha256": hashes.SHA256(), "sha384": hashes.SHA384(), "sha512": hashes.SHA512()}
RSA_SCHEME = {"sha256": 0x0401, "sha384": 0x0501, "sha512": 0x0601}
EC_SCHEME = {"sha256": 0x0403, "sha384": 0x0503}

def spki(pub):
    return pub.public_bytes(serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo)

def flip(b):
    b = bytearray(b); b[len(b) // 2] ^= 1; return bytes(b)

# hashes
for n in (0, 1, 55, 56, 111, 112, 127, 128, 129, 1000):
    m = bytes(random.getrandbits(8) for _ in range(n))
    lines.append("HASH %s %s %s %s" % (m.hex() or "-", hashlib.sha256(m).hexdigest(), hashlib.sha384(m).hexdigest(), hashlib.sha512(m).hexdigest()))

# RSA signatures
for bits in (2048, 3072, 4096):
    key = rsa.generate_private_key(65537, bits)
    for hn in ("sha256", "sha384", "sha512"):
        msg = bytes(random.getrandbits(8) for _ in range(random.randint(1, 300)))
        sig = key.sign(msg, padding.PKCS1v15(), H[hn])
        lines.append("SIG %d %s %s %s 1" % (RSA_SCHEME[hn], spki(key.public_key()).hex(), msg.hex(), sig.hex()))
        lines.append("SIG %d %s %s %s 0" % (RSA_SCHEME[hn], spki(key.public_key()).hex(), flip(msg).hex(), sig.hex()))
        lines.append("SIG %d %s %s %s 0" % (RSA_SCHEME[hn], spki(key.public_key()).hex(), msg.hex(), flip(sig).hex()))
        other = RSA_SCHEME["sha384" if hn == "sha256" else "sha256"]
        lines.append("SIG %d %s %s %s 0" % (other, spki(key.public_key()).hex(), msg.hex(), sig.hex()))

# ECDSA signatures: many, so the arithmetic is exercised
for curve, bits, hs in ((ec.SECP256R1(), 256, ("sha256", "sha384")), (ec.SECP384R1(), 384, ("sha384", "sha256"))):
    for k in range(25):
        key = ec.generate_private_key(curve)
        hn = hs[k % 2]
        msg = bytes(random.getrandbits(8) for _ in range(random.randint(0, 200)))
        sig = key.sign(msg, ec.ECDSA(H[hn]))
        scheme = 0x0403 if bits == 256 else 0x0503
        hm = {"sha256": 0x0403, "sha384": 0x0503}
        # the scheme fixes the curve and the hash; a mismatching hash is built by hand below
        if (bits == 256 and hn == "sha256") or (bits == 384 and hn == "sha384"):
            lines.append("SIG %d %s %s %s 1" % (scheme, spki(key.public_key()).hex(), msg.hex(), sig.hex()))
            if k < 6:
                lines.append("SIG %d %s %s %s 0" % (scheme, spki(key.public_key()).hex(), flip(msg + b"x").hex(), sig.hex()))
                lines.append("SIG %d %s %s %s 0" % (scheme, spki(key.public_key()).hex(), msg.hex(), flip(sig).hex()))

# certificate chains
def name(cn):
    return x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, cn)])

NOW = datetime.datetime(2026, 12, 6, 12, 0, 0)
NOWTS = int(NOW.replace(tzinfo=datetime.timezone.utc).timestamp())

def make_cert(subject_cn, subject_key, issuer_cn, issuer_key, ca, hosts=None, days=(-100, 300), hash_alg=hashes.SHA256()):
    b = (x509.CertificateBuilder().subject_name(name(subject_cn)).issuer_name(name(issuer_cn)).public_key(subject_key.public_key())
         .serial_number(random.getrandbits(64)).not_valid_before(NOW + datetime.timedelta(days=days[0])).not_valid_after(NOW + datetime.timedelta(days=days[1])))
    b = b.add_extension(x509.BasicConstraints(ca=ca, path_length=None), critical=True)
    if hosts:
        b = b.add_extension(x509.SubjectAlternativeName([x509.DNSName(h) for h in hosts]), critical=False)
    return b.sign(issuer_key, hash_alg)

def der(c):
    return c.public_bytes(serialization.Encoding.DER)

def chain_line(host, expect, certs, now=NOWTS):
    lines.append("CHAIN %s %d %d %s" % (host, now, expect, ",".join(der(c).hex() for c in certs)))

roots_pem = b""
def new_key(kind):
    return rsa.generate_private_key(65537, 2048) if kind == "rsa" else ec.generate_private_key(ec.SECP256R1() if kind == "ec256" else ec.SECP384R1())

for kind_root, kind_mid, kind_leaf in (("rsa", "rsa", "rsa"), ("ec384", "ec256", "ec256"), ("rsa", "ec256", "ec384"), ("ec256", "rsa", "rsa")):
    rk, mk, lk = new_key(kind_root), new_key(kind_mid), new_key(kind_leaf)
    hroot = hashes.SHA384() if kind_root == "ec384" else hashes.SHA256()
    root = make_cert("Test Root %s" % kind_root, rk, "Test Root %s" % kind_root, rk, True, hash_alg=hroot)
    mid = make_cert("Test Mid %s" % kind_mid, mk, "Test Root %s" % kind_root, rk, True, hash_alg=hroot)
    hl = hashes.SHA384() if kind_mid == "ec256" and kind_leaf == "ec384" else hashes.SHA256()
    leaf = make_cert("leaf", lk, "Test Mid %s" % kind_mid, mk, False, ["example.test", "*.wild.test"], hash_alg=hl)
    roots_pem += root.public_bytes(serialization.Encoding.PEM)
    tag = "%s-%s-%s" % (kind_root, kind_mid, kind_leaf)
    chain_line("example.test", 1, [leaf, mid])
    chain_line("EXAMPLE.test", 1, [leaf, mid])
    chain_line("a.wild.test", 1, [leaf, mid])
    chain_line("a.b.wild.test", 0, [leaf, mid])
    chain_line("wild.test", 0, [leaf, mid])
    chain_line("other.test", 0, [leaf, mid])
    chain_line("example.test", 0, [leaf])                       # the intermediate is missing
    chain_line("example.test", 1, [leaf, mid, root])           # the root sent as well
    chain_line("example.test", 0, [mid, leaf])                 # the wrong order for the site
    chain_line("example.test", 0, [leaf, mid], now=NOWTS + 86400 * 400)   # expired
    chain_line("example.test", 0, [leaf, mid], now=NOWTS - 86400 * 200)   # not valid yet
    chain_line("example.test", 1, [leaf, mid], now=0)           # date checks skipped
    bad = bytearray(der(leaf)); bad[len(bad) - 10] ^= 1
    lines.append("CHAIN example.test %d 0 %s,%s" % (NOWTS, bad.hex(), der(mid).hex()))   # a changed signature
    # a leaf for another key but the same names, signed by an unknown CA
    xk = new_key(kind_leaf); ek = new_key("rsa")
    evil_root = make_cert("Evil Root", ek, "Evil Root", ek, True)
    evil = make_cert("leaf", xk, "Evil Root", ek, False, ["example.test"])
    chain_line("example.test", 0, [evil, evil_root])           # not a root this app trusts
    # a leaf that says it is signed by the mid but is not
    fake = make_cert("leaf", lk, "Test Mid %s" % kind_mid, ek, False, ["example.test"])
    chain_line("example.test", 0, [fake, mid])
    # an intermediate that is not a CA
    notca = make_cert("Test Mid %s" % kind_mid, mk, "Test Root %s" % kind_root, rk, False, hash_alg=hroot)
    leaf2 = make_cert("leaf", lk, "Test Mid %s" % kind_mid, mk, False, ["example.test"], hash_alg=hl)
    chain_line("example.test", 0, [leaf2, notca])

os.makedirs(out, exist_ok=True)
open(out + "/cases.txt", "w").write("\n".join(lines) + "\n")
open(out + "/roots.pem", "wb").write(roots_pem)
print(len(lines), "cases")
