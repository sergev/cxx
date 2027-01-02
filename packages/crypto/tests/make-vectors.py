#!/usr/bin/env python3
# Writes tests/vectors.cpp: signatures made by OpenSSL, and results of calculations in Python, which
# has large numbers of its own. Needs OpenSSL 3.5. This includes cases that do not happen by chance.
#
#   packages/crypto/tests/make-vectors.py
#
# Each run gives other keys, so run it only to change something here.
import hashlib
import os
import re
import secrets
import subprocess
import tempfile

lines = []


def add(*parts):
    lines.append(" ".join(p.hex() if isinstance(p, bytes) else str(p) for p in parts))


def openssl(*arguments, data=b""):
    return subprocess.run(["openssl", *arguments], input=data, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, check=True).stdout


os.chdir(tempfile.mkdtemp())
message = b"a message"
kinds = ["sha256", "sha384", "sha512"]
digests = {kind: hashlib.new(kind, message).digest() for kind in kinds}
with open("message", "wb") as file:
    file.write(message)

# RSA


def rsa_key(bits, exponent):
    openssl("genpkey", "-algorithm", "RSA", "-pkeyopt", f"rsa_keygen_bits:{bits}",
            "-pkeyopt", f"rsa_keygen_pubexp:{exponent}", "-out", "key.pem")
    text = openssl("pkey", "-in", "key.pem", "-noout", "-text").decode()
    part = lambda name: int(re.search(name + r":\s*((?:[0-9a-f]{2}[:\s]*)+)", text)[1]
                            .replace(":", "").replace("\n", "").replace(" ", ""), 16)
    return part("modulus"), part("privateExponent")


def odd_rsa_key(bits, exponent):  # OpenSSL rounds the size
    while True:
        p, q = (int(openssl("prime", "-generate", "-bits", str(bits // 2 + i))) for i in (0, 1))
        n, phi = p * q, (p - 1) * (q - 1)
        if n.bit_length() == bits and phi % exponent:
            return n, pow(exponent, -1, phi)


def number(value, size):
    return value.to_bytes(size, "big")


prefix = bytes.fromhex("3031300d060960864801650304020105000420")
digest = digests["sha256"]
for bits, exponent in (2048, 65537), (2049, 65537), (2055, 3), (3072, 65537), (4096, 65537), (8192, 65537), (1024, 65537):
    n, d = (odd_rsa_key if bits % 8 else rsa_key)(bits, exponent)
    assert n.bit_length() == bits
    size = (bits + 7) // 8
    key = number(n, size), number(exponent, 3)
    good = "good" if bits >= 2048 else "bad"
    for kind in kinds if bits % 8 == 0 else []:
        if bits < 2048 and kind != "sha256":
            continue  # too small for it
        for form in "pkcs1", "pss":
            options = ["-sigopt", "rsa_padding_mode:pss", "-sigopt", "rsa_pss_saltlen:digest"]
            signature = openssl("dgst", f"-{kind}", *(options if form == "pss" else []), "-sign",
                                "key.pem", "message")
            add(good, form, kind, *key, digests[kind], signature)
            if kind != "sha256" or bits > 3072:
                continue
            add("bad", form, kind, *key, hashlib.sha256(b"another").digest(), signature)
            add("bad", "pss" if form == "pkcs1" else "pkcs1", kind, *key, digest, signature)
            add("bad", form, kind, *key, digest, signature[1:])
            add("bad", form, kind, *key, digest, b"\0" + signature)
            changed = bytearray(signature)
            changed[size // 2] ^= 1
            add("bad", form, kind, *key, digest, bytes(changed))
            if int.from_bytes(signature, "big") + n < 1 << (8 * size):
                add("bad", form, kind, *key, digest, number(int.from_bytes(signature, "big") + n, size))
            add("bad", form, kind, number(n + 1, size), key[1], digest, signature)
            add("bad", form, kind, key[0], b"\1", digest, signature)
    if bits < 2048 or bits > 3072:
        continue

    def sign(name, kind, content):  # anything that is as long as the modulus
        assert len(content) == size
        add(name, *kind, *key, digest, number(pow(int.from_bytes(content, "big"), d, n), size))

    pkcs1 = "pkcs1", "sha256"
    end = b"\0" + prefix + digest
    sign("good", pkcs1, b"\0\1" + b"\xff" * (size - 2 - len(end)) + end)
    sign("bad", pkcs1, b"\0\2" + b"\xff" * (size - 2 - len(end)) + end)
    sign("bad", pkcs1, b"\0\1" + b"\xff" * 8 + end + bytes(size - 10 - len(end)))  # CVE-2006-4339
    sign("bad", pkcs1, b"\0\1" + b"\xff" * 8 + bytes(size - 10 - len(end)) + end)
    sign("bad", pkcs1, b"\0\1" + b"\xff" * (size - 2 - 33) + b"\0" + digest)
    short = b"\0" + bytes.fromhex("302f300b0609608648016503040201") + b"\4\x20" + digest  # no NULL
    sign("bad", pkcs1, b"\0\1" + b"\xff" * (size - 2 - len(short)) + short)
    wrong = b"\0" + bytes.fromhex("3031300d060960864801650304020205000420") + digest  # another hash
    sign("bad", pkcs1, b"\0\1" + b"\xff" * (size - 2 - len(wrong)) + wrong)

    def pss(name, salt_size=32, last=0xBC, one=1, zero=0, top=0):
        salt = os.urandom(salt_size)
        h = hashlib.sha256(bytes(8) + digest + salt).digest()
        length = (bits - 1 + 7) // 8
        block = bytearray(length - 33 - salt_size - 1) + bytes([one]) + salt
        block[1] = zero
        mask = b"".join(hashlib.sha256(h + number(i, 4)).digest() for i in range(40))
        block = bytearray(a ^ b for a, b in zip(block, mask))
        block[0] &= 0xFF >> (8 * length - (bits - 1))
        block[0] |= top
        sign(name, ("pss", "sha256"), bytes(size - length) + block + h + bytes([last]))

    pss("good")
    pss("bad", salt_size=20)
    pss("bad", salt_size=33)
    pss("bad", salt_size=0)
    pss("bad", last=0xBD)
    pss("bad", one=2)
    pss("bad", zero=1)
    if bits == 2055:
        pss("bad", top=0x40)

# Elliptic curves


class Curve:
    def __init__(self, name, openssl_name, p, b, n, g):
        self.name, self.openssl_name, self.p, self.b, self.n, self.g = name, openssl_name, p, b, n, g
        self.size = p.bit_length() // 8

    def add(self, a, b):
        if a is None or b is None:
            return a or b
        p = self.p
        if a[0] == b[0]:
            if (a[1] + b[1]) % p == 0:
                return None
            slope = (3 * a[0] * a[0] - 3) * pow(2 * a[1], -1, p)
        else:
            slope = (b[1] - a[1]) * pow(b[0] - a[0], -1, p)
        x = (slope * slope - a[0] - b[0]) % p
        return x, (slope * (a[0] - x) - a[1]) % p

    def multiply(self, k, a):
        result = None
        while k:
            if k & 1:
                result = self.add(result, a)
            a = self.add(a, a)
            k >>= 1
        return result

    def encode(self, a):
        return b"\4" + number(a[0], self.size) + number(a[1], self.size)

    def lift(self, x):
        y2 = (x**3 - 3 * x + self.b) % self.p
        y = pow(y2, (self.p + 1) // 4, self.p)
        return (x, y) if y * y % self.p == y2 else None


curves = [
    Curve("p256", "P-256", 2**256 - 2**224 + 2**192 + 2**96 - 1,
          0x5AC635D8AA3A93E7B3EBBD55769886BC651D06B0CC53B0F63BCE3C3E27D2604B,
          0xFFFFFFFF00000000FFFFFFFFFFFFFFFFBCE6FAADA7179E84F3B9CAC2FC632551,
          (0x6B17D1F2E12C4247F8BCE6E563A440F277037D812DEB33A0F4A13945D898C296,
           0x4FE342E2FE1A7F9B8EE7EB4A7C0F9E162BCE33576B315ECECBB6406837BF51F5)),
    Curve("p384", "P-384", 2**384 - 2**128 - 2**96 + 2**32 - 1,
          int("b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef", 16),
          int("ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973", 16),
          (int("aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7", 16),
           int("3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f", 16))),
]


def der(*values):
    body = b""
    for value in values:
        content = value if isinstance(value, bytes) else number(value, value.bit_length() // 8 + 1)
        body += b"\2" + bytes([len(content)]) + content
    return b"\x30" + bytes([len(body)]) + body


for curve in curves:
    n, g, size, form = curve.n, curve.g, curve.size, curve.name
    assert curve.multiply(n, g) is None and curve.lift(g[0])
    openssl("genpkey", "-algorithm", "EC", "-pkeyopt", f"ec_paramgen_curve:{curve.openssl_name}", "-out",
            "key.pem")
    key = openssl("pkey", "-in", "key.pem", "-pubout", "-outform", "DER")[-(1 + 2 * size):]
    point = int.from_bytes(key[1:1 + size], "big"), int.from_bytes(key[1 + size:], "big")
    for kind in kinds:
        for _ in range(3):
            signature = openssl("dgst", f"-{kind}", "-sign", "key.pem", "message")
            add("good", form, kind, key, "-", digests[kind], signature)
    add("bad", form, "sha256", key, "-", digests["sha384"][:32], signature)

    # Signatures that do not depend on chance (RFC 6979)
    text = openssl("pkey", "-in", "key.pem", "-noout", "-text").decode()
    secret = bytes.fromhex(text.split("priv:")[1].split("pub:")[0].replace(":", "").replace(" ", "").replace("\n", ""))[-size:].rjust(size, b"\0")
    for kind in kinds:
        for i in range(4):
            with open("other", "wb") as file:
                file.write(bytes([i]))
            signature = openssl("dgst", f"-{kind}", "-sigopt", "nonce-type:1", "-sign", "key.pem", "other")
            add("signed", form, kind, secret, hashlib.new(kind, bytes([i])).digest(), signature)

    # Our own signatures
    def sign(d, e, k):
        r = curve.multiply(k, g)[0] % n
        return r, pow(k, -1, n) * (e + r * d) % n

    def check(name, public, e, signature):
        add(name, form, "sha256", curve.encode(public), "-", number(e, size), signature)

    d, e, k = (secrets.randbelow(n - 1) + 1 for _ in range(3))
    public = curve.multiply(d, g)
    r, s = sign(d, e, k)
    check("good", public, e, der(r, s))
    check("good", public, e, der(r, n - s))
    for bad in [(0, s), (r, 0), (0, 0), (r + n, s), (r, s + n), (n, s), (r, n), (r ^ 1, s), (r, s ^ 1),
                (b"\0\0" + number(r, size), s), (b"", s), (r, b""), (number(n - r, size + 1), s),
                (number((1 << 8 * size) - r, size), s)]:
        check("bad", public, e, der(*bad))
    good = der(r, s)
    check("bad", public, e, good + b"\0")
    check("bad", public, e, good[:-1])
    check("bad", public, e, b"\x31" + good[1:])
    check("bad", public, e, b"\x30\x81" + good[1:])
    check("bad", public, e, good[:1] + bytes([good[1] + 2]) + good[2:] + b"\5\0")
    check("bad", public, e, b"")
    check("bad", (public[0], public[1] ^ 1), e, good)
    check("bad", (0, 0), e, good)
    add("bad", form, "sha256", b"\6" + curve.encode(public)[1:], "-", number(e, size), good)
    add("bad", form, "sha256", curve.encode(public)[:-1], "-", number(e, size), good)
    check("good", public, 0, der(*sign(d, 0, k)))
    if (1 << 8 * size) - n > 5:
        check("good", public, n + 5, der(*sign(d, 5, k)))
    check("good", g, e, der(*sign(1, e, k)))
    # Both parts of the sum are the same, or opposite.
    r = curve.multiply(k, g)[0] % n
    check("good", public, r * d % n, der(*sign(d, r * d % n, k)))
    check("bad", public, -r * d % n, der(r, s))
    # x is larger than the order, so r is not x.
    x = n + 1
    while not curve.lift(x):
        x += 1
    nonce_point, s = curve.lift(x), 12345
    r = x - n
    special = curve.multiply(pow(r, -1, n), curve.add(curve.multiply(s, nonce_point), curve.multiply(n - e, g)))
    check("good", special, e, der(r, s))
    check("bad", special, e, der(r + 1, s))

    # Key exchange
    for secret in [1, 2, 3, 4, 5, n - 1, n - 2, 1 << (8 * size - 2)] + [secrets.randbelow(n) for _ in range(5)]:
        add("exchange", form, number(secret, size), curve.encode(public), curve.encode(curve.multiply(secret, g)),
            number(curve.multiply(secret, public)[0], size))
    add("no-exchange", form, curve.encode((public[0], public[1] ^ 1)))
    add("no-exchange", form, curve.encode((public[0] ^ 1, public[1])))
    add("no-exchange", form, curve.encode((0, 0)))
    add("no-exchange", form, curve.encode((curve.p, curve.lift(0)[1] if curve.lift(0) else 1)))
    add("no-exchange", form, bytes(1 + 2 * size))
    add("no-exchange", form, b"\0")
    add("no-secret", form, bytes(size))
    add("no-secret", form, number(n, size))
    add("no-secret", form, b"\xff" * size)
    add("no-secret", form, number(1, size - 1))

# X25519, in the simplest way
p = 2**255 - 19


def x25519(k, u):
    k = bytearray(k)
    k[0] &= 248
    k[31] = k[31] & 127 | 64
    k = int.from_bytes(k, "little")
    x1 = (int.from_bytes(u, "little") & (1 << 255) - 1) % p
    a, b = (1, 0), (x1, 1)
    for bit in range(254, -1, -1):
        if k >> bit & 1:
            a, b = b, a
        s, d = (a[0] + a[1])**2 % p, (a[0] - a[1])**2 % p
        e = s - d
        da, cb = (b[0] - b[1]) * (a[0] + a[1]), (b[0] + b[1]) * (a[0] - a[1])
        a, b = (s * d % p, e * (s + 121665 * e) % p), ((da + cb)**2 % p, x1 * (da - cb)**2 % p)
        if k >> bit & 1:
            a, b = b, a
    return (a[0] * pow(a[1], -1, p) % p).to_bytes(32, "little")


for u in [2, 9, 16, p - 2, p + 2, p + 3, p + 18, 2**255 + 9, 2**256 - 1, 2**252 - 1,
          2**64 - 1, 2**128 - 1, 2**192 - 1] + [secrets.randbelow(2**256) for _ in range(20)]:
    secret, u = os.urandom(32), u.to_bytes(32, "little")
    add("exchange", "x25519", secret, u, x25519(secret, (9).to_bytes(32, "little")), x25519(secret, u))
for u in 0, 1, p - 1, p, p + 1, 2**255, 2**255 + 1:  # points of a small group
    add("no-exchange", "x25519", u.to_bytes(32, "little"))

# X25519MLKEM768. OpenSSL calculates ML-KEM, and the changed answers show what it gets from wrong ones.


def file_with(data):
    with open("answer", "wb") as file:
        file.write(data)
    return "answer"


for i in range(6):
    seed, secret, other = os.urandom(64), os.urandom(32), os.urandom(32)
    openssl("genpkey", "-algorithm", "ML-KEM-768", "-pkeyopt", f"hexseed:{seed.hex()}", "-out", "kem.pem")
    public = openssl("pkey", "-in", "kem.pem", "-pubout", "-outform", "DER")[-1184:] + x25519(secret, (9).to_bytes(32, "little"))
    openssl("pkeyutl", "-encap", "-inkey", "kem.pem", "-secret", "shared", "-out", "answer")
    with open("answer", "rb") as file:
        answer = bytearray(file.read())
    if i == 3:
        answer[0] ^= 1
    elif i == 4:
        answer[-1] ^= 128
    elif i == 5:
        answer = bytearray(b"\xff" * 1088)
    openssl("pkeyutl", "-decap", "-inkey", "kem.pem", "-in", file_with(answer), "-secret", "shared")
    with open("shared", "rb") as file:
        shared = file.read()
    add("exchange", "x25519_mlkem768", seed + secret, bytes(answer) + x25519(other, (9).to_bytes(32, "little")), public,
        shared + x25519(other, public[-32:]))

# ChaCha20-Poly1305, also in the simplest way


def chacha20(key, nonce, counter, data):
    words = lambda b: [int.from_bytes(b[i:i + 4], "little") for i in range(0, len(b), 4)]
    result = b""
    for at in range(0, len(data), 64):
        start = words(b"expand 32-byte k") + words(key) + [counter + at // 64] + words(nonce)
        s = start[:]

        def mix(a, b, c, d):
            for x, y, z, bits in (a, b, d, 16), (c, d, b, 12), (a, b, d, 8), (c, d, b, 7):
                s[x] = (s[x] + s[y]) % 2**32
                v = s[z] ^ s[x]
                s[z] = (v << bits | v >> (32 - bits)) % 2**32

        for _ in range(10):
            for i in range(4):
                mix(i, 4 + i, 8 + i, 12 + i)
            for i in range(4):
                mix(i, 4 + (i + 1) % 4, 8 + (i + 2) % 4, 12 + (i + 3) % 4)
        stream = b"".join(((a + b) % 2**32).to_bytes(4, "little") for a, b in zip(s, start))
        result += bytes(a ^ b for a, b in zip(data[at:at + 64], stream))
    return result


for size in 0, 1, 15, 16, 17, 63, 64, 65, 300:
    key, nonce, extra, data = os.urandom(32), os.urandom(12), os.urandom(size % 29), os.urandom(size)
    one_time = chacha20(key, nonce, 0, bytes(32))
    packed = chacha20(key, nonce, 1, data)
    pad = lambda b: b + bytes(-len(b) % 16)
    blocks = pad(extra) + pad(packed) + len(extra).to_bytes(8, "little") + size.to_bytes(8, "little")
    r, total = int.from_bytes(one_time[:16], "little") & 0x0FFFFFFC0FFFFFFC0FFFFFFC0FFFFFFF, 0
    for at in range(0, len(blocks), 16):
        total = (total + int.from_bytes(blocks[at:at + 16] + b"\1", "little")) * r % (2**130 - 5)
    tag = (total + int.from_bytes(one_time[16:], "little")) % 2**128
    add("chacha20_poly1305", key, nonce, extra or "-", data or "-", packed or "-", tag.to_bytes(16, "little"))

with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "vectors.cpp"), "w") as file:
    file.write("// Written by make-vectors.py.\n//\n"
               "//   good|bad pkcs1|pss|p256|p384 <hash> <key> <exponent|-> <digest> <signature>\n"
               "//   signed p256|p384 <hash> <secret> <digest> <signature>\n"
               "//   exchange <group> <secret> <public key of the other side> <own public key> <result>\n"
               "//   no-exchange <group> <public key of the other side>\n"
               "//   no-secret <group> <secret>\n"
               "//   chacha20_poly1305 <key> <nonce> <extra|-> <data|-> <encrypted|-> <tag>\n"
               "import core;\n\ncore::Str vectors() {\n    return\n")
    for line in lines:
        pieces = [line[i:i + 92] for i in range(0, len(line), 92)]
        for i, piece in enumerate(pieces):
            file.write('        "' + piece + ("\\n" if i == len(pieces) - 1 else "") + '"\n')
    file.write("        ;\n}\n")
print(len(lines), "vectors")
