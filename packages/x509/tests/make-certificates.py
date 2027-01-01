#!/usr/bin/env python3
# Writes tests/certificates.cpp: certificates, and what must be the result of checking them. The
# certificates are put together here byte by byte, because other programs refuse to make wrong ones.
# OpenSSL makes the keys and the signatures.
#
#   packages/x509/tests/make-certificates.py
import os
import subprocess
import tempfile

os.chdir(tempfile.mkdtemp())


def openssl(*arguments, data=b""):
    return subprocess.run(["openssl", *arguments], input=data, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL, check=True).stdout


# DER


def value(tag, *parts):
    content = b"".join(parts)
    size = len(content)
    if size < 128:
        return bytes([tag, size]) + content
    encoded = size.to_bytes((size.bit_length() + 7) // 8, "big")
    return bytes([tag, 128 + len(encoded)]) + encoded + content


def oid(text):
    numbers = [int(n) for n in text.split(".")]
    content = b""
    for n in [numbers[0] * 40 + numbers[1]] + numbers[2:]:
        part = bytes([n & 127])
        while n := n >> 7:
            part = bytes([n & 127 | 128]) + part
        content += part
    return value(6, content)


seq = lambda *parts: value(0x30, *parts)
integer = lambda n: value(2, n.to_bytes(n.bit_length() // 8 + 1, "big"))
octets = lambda *parts: value(4, *parts)
bits = lambda data, unused=0: value(3, bytes([unused]), data)
boolean = lambda b: value(1, b"\xff" if b else b"\0")
NULL = b"\5\0"


def name(common, kind=0x0C, organization="Test"):
    part = lambda id, text, tag: value(0x31, seq(oid(id), value(tag, text.encode())))
    return seq(part("2.5.4.10", organization, kind), part("2.5.4.3", common, kind))


def extension(id, content, critical=False):
    return seq(oid(id), boolean(True) if critical else b"", octets(content))


def basic(ca=True, limit=None, critical=True):
    return extension("2.5.29.19", seq(boolean(True) if ca else b"", integer(limit) if limit is not None else b""),
                     critical)


def usage(*numbers):
    n = sum(0x80 >> i for i in numbers)
    return extension("2.5.29.15", bits(bytes([n])), True)


def purposes(*ids):
    return extension("2.5.29.37", seq(*map(oid, ids)))


SERVER, CLIENT, ANY = "1.3.6.1.5.5.7.3.1", "1.3.6.1.5.5.7.3.2", "2.5.29.37.0"
dns = lambda text: value(0x82, text.encode())
ip = lambda *numbers: value(0x87, bytes(numbers))
names = lambda *parts: extension("2.5.29.17", seq(*parts))


def constraints(permitted=(), excluded=(), critical=True):
    trees = lambda tag, items: value(tag, *map(seq, items)) if items else b""
    return extension("2.5.29.30", seq(trees(0xA0, permitted), trees(0xA1, excluded)), critical)


# Keys and signatures

keys = {}


def key(label, kind="P-256"):
    if label not in keys:
        file = f"{len(keys)}.pem"
        if kind.startswith("rsa"):
            openssl("genpkey", "-algorithm", "RSA", "-pkeyopt", f"rsa_keygen_bits:{kind[3:]}", "-out", file)
        elif kind == "ed25519":
            openssl("genpkey", "-algorithm", "ED25519", "-out", file)
        else:
            openssl("genpkey", "-algorithm", "EC", "-pkeyopt", f"ec_paramgen_curve:{kind}", "-out", file)
        keys[label] = file, openssl("pkey", "-in", file, "-pubout", "-outform", "DER")
    return keys[label]


hashes = {"sha256": 1, "sha384": 2, "sha512": 3}
hash_id = lambda name: seq(oid(f"2.16.840.1.101.3.4.2.{hashes[name]}"), NULL)


def pss_algorithm(name, mask=None, salt=None):
    return seq(oid("1.2.840.113549.1.1.10"), seq(
        value(0xA0, hash_id(name)),
        value(0xA1, seq(oid("1.2.840.113549.1.1.8"), hash_id(mask or name))),
        value(0xA2, integer(salt or {"sha256": 32, "sha384": 48, "sha512": 64}[name]))))


algorithms = {
    "ecdsa-sha256": seq(oid("1.2.840.10045.4.3.2")),
    "ecdsa-sha384": seq(oid("1.2.840.10045.4.3.3")),
    "ecdsa-sha512": seq(oid("1.2.840.10045.4.3.4")),
    "ecdsa-sha1": seq(oid("1.2.840.10045.4.1")),
    "rsa-sha1": seq(oid("1.2.840.113549.1.1.5"), NULL),
    "rsa-sha256": seq(oid("1.2.840.113549.1.1.11"), NULL),
    "rsa-sha384": seq(oid("1.2.840.113549.1.1.12"), NULL),
    "rsa-sha512": seq(oid("1.2.840.113549.1.1.13"), NULL),
    "pss-sha256": pss_algorithm("sha256"),
    "pss-sha384": pss_algorithm("sha384"),
    "pss-sha512": pss_algorithm("sha512"),
}


def sign(file, algorithm, data):
    form, digest = algorithm.split("-")
    options = ["-sigopt", "rsa_padding_mode:pss", "-sigopt", "rsa_pss_saltlen:digest"] if form == "pss" else []
    return openssl("dgst", f"-{digest}", *options, "-sign", file, data=data)


# Certificates

lines = []
time = lambda text: value(0x17 if len(text) == 13 else 0x18, text.encode())
NOW = 1798761600  # 2027-01-01


def certificate(label, subject, issuer, extensions=(), owner=None, signer=None, since="200101000000Z",
                until="21200101000000Z", version=3, algorithm="ecdsa-sha256", inner=None, outer=None,
                spki=None, after=b"", damage=None, raw_extensions=None):
    """`subject` and `issuer` are names of authorities, or DER. Their keys have the same names."""
    owner = owner or (subject if isinstance(subject, str) else label)
    signer = signer or issuer
    der = lambda n: name(n) if isinstance(n, str) else n
    parts = [value(0xA0, integer(version - 1)) if version > 1 else b"", integer(len(lines) + 1),
             inner or algorithms[algorithm], der(issuer), seq(time(since), time(until)), der(subject),
             spki or key(owner)[1]]
    if raw_extensions is not None:
        parts.append(raw_extensions)
    elif extensions:
        parts.append(value(0xA3, seq(*extensions)))
    signed = seq(*parts)
    signature = sign(key(signer)[0], algorithm, signed)
    if damage == "signature":
        signature = sign(key(signer)[0], algorithm, signed + b"x")
    if damage == "name":
        signed = signed.replace(b"good.example", b"evil.example")
    result = seq(signed, outer or inner or algorithms[algorithm], bits(signature)) + after
    lines.append(f"certificate {label} {result.hex()}")


def case(expected, roots, chain, host="good.example", now=NOW):
    lines.append(f"case {expected} {host or '-'} {now} {roots or '-'} {chain}")


def malformed(label, **options):
    options.setdefault("extensions", LEAF)
    certificate(label, name("leaf"), "root", owner="leaf", **options)
    lines.append(f"refused {options_expected.pop() if options_expected else 'malformed'} {label}")


options_expected = []
CA = [basic(), usage(5, 6)]
LEAF = [basic(False, critical=False), usage(0), purposes(SERVER, CLIENT), names(dns("good.example"))]

# The normal case: root, intermediate, server
certificate("root", "root", "root", CA)
certificate("middle", "middle", "root", CA + [purposes(SERVER)])
certificate("leaf", name("leaf"), "middle", LEAF)
certificate("direct", name("leaf"), "root", LEAF, owner="leaf")
case("good", "root", "leaf,middle")
case("good", "root", "leaf,middle,root")
case("good", "root", "leaf,root,direct,middle")
case("good", "root", "direct")
case("good", "middle", "leaf")  # a root need not have signed itself
case("unknown_issuer", "root", "leaf")
case("unknown_issuer", "-", "leaf,middle,root")
case("unknown_issuer", "-", "root")
case("unknown_issuer", "leaf", "leaf,middle")  # not its own authority

# Time
certificate("old", name("leaf"), "root", LEAF, owner="leaf", until="201231235959Z")
certificate("future", name("leaf"), "root", LEAF, owner="leaf", since="20500101000000Z")
case("expired", "root", "old")
case("good", "root", "old", now=1609459199)
case("expired", "root", "old", now=1609459200)
case("not_yet_valid", "root", "future")
case("good", "root", "future", now=2524608000)
case("not_yet_valid", "root", "future", now=2524607999)
certificate("old-middle", "middle", "root", CA, until="201231235959Z")
case("expired", "root", "leaf,old-middle")
case("good", "root", "leaf,old-middle,middle")
certificate("old-root", "root", "root", CA, until="201231235959Z")
case("expired", "old-root", "direct")
case("good", "old-root,root", "direct")

# Names
certificate("many", name("common.example"), "root",
            [names(value(0x81, b"a@mail.example"), dns("one.example"), dns("*.two.example"), dns("UPPER.example"),
                   dns("*"), dns("*.com"), dns("w*.three.example"), dns("a.*.four.example"), ip(192, 0, 2, 1),
                   ip(0x20, 1, 0xD, 0xB8, *[0] * 11, 1), dns("192.0.2.9"), dns("x.example\0.evil"),
                   value(0x86, b"https://uri.example"), dns("*.*.five.example"))], owner="leaf")
for host in ["one.example", "ONE.example", "one.example.", "a.two.example", "A.TWO.example", "upper.EXAMPLE", "192.0.2.1",
             "2001:db8::1", "2001:0db8:0::0:1"]:
    case("good", "root", "many", host)
for host in ["common.example", "two.example", ".two.example", "a.b.two.example", "atwo.example", "example.com", "localhost",
             "www.three.example", "w.three.example", "a.b.four.example", "a.b.five.example", "192.0.2.2", "192.0.2.9",
             "2001:db8::2", "x.example", "uri.example", "https://uri.example", "a@mail.example", "mail.example",
             "one.example..", "*.two.example", "*", "", "one.example/", "one.example:443"]:
    case("wrong_name", "root", "many", host)
certificate("no-names", name("good.example"), "root", LEAF[:3], owner="leaf")
case("wrong_name", "root", "no-names")
certificate("version-1", name("good.example"), "root", owner="leaf", version=1)
case("wrong_name", "root", "version-1")

# Purposes
for label, extensions in [("for-clients", [purposes(CLIENT)]), ("for-keys", [usage(2)])]:
    certificate(label, name("leaf"), "root", [names(dns("good.example"))] + extensions, owner="leaf")
    case("wrong_purpose", "root", label)
certificate("for-all", name("leaf"), "root", [names(dns("good.example")), purposes(ANY)], owner="leaf")
case("good", "root", "for-all")
certificate("client-middle", "middle", "root", CA + [purposes(CLIENT)])
case("wrong_purpose", "root", "leaf,client-middle")
case("wrong_purpose", "client-middle", "leaf")

# Authorities
for label, extensions in [("no-authority", [basic(False)]), ("no-basic", [usage(5)]), ("no-signing", [basic(), usage(0)]),
                          ("only-limit", [extension("2.5.29.19", seq(integer(3)), True)])]:
    certificate(label, "middle", "root", extensions)
    case("unknown_issuer", "root", f"leaf,{label}")
    case("unknown_issuer", label, "leaf")
certificate("no-usage", "middle", "root", [basic()])
case("good", "root", "leaf,no-usage")
certificate("old-style", "middle", "middle", version=1)
case("good", "old-style", "leaf")  # as a root
case("unknown_issuer", "root", "leaf,old-style")
certificate("old-middle-1", "middle", "root", version=1)
case("unknown_issuer", "root", "leaf,old-middle-1")
certificate("leaf-as-authority", name("victim"), name("leaf"), LEAF, signer="leaf")
case("unknown_issuer", "root", "leaf-as-authority,direct")

# Limits for the path
certificate("limit-0", "middle", "root", [basic(limit=0)])
certificate("limit-1", "middle", "root", [basic(limit=1)])
certificate("lower", "lower", "middle", CA)
certificate("lower-leaf", name("leaf"), "lower", LEAF, owner="leaf")
certificate("middle-own", "middle", "middle", CA, owner="middle-2")
certificate("middle-2-leaf", name("leaf"), "middle", LEAF, owner="leaf", signer="middle-2")
case("good", "root", "leaf,limit-0")
case("unknown_issuer", "root", "lower-leaf,lower,limit-0")
case("good", "root", "lower-leaf,lower,limit-1")
case("unknown_issuer", "limit-0", "lower-leaf,lower")
case("good", "limit-1", "lower-leaf,lower")
case("good", "root", "middle-2-leaf,middle-own,limit-0")  # does not count
for count in 8, 9:
    chain = []
    for i in range(count):
        label = f"chain-{count}-{i}"
        certificate(label, label, f"chain-{count}-{i - 1}" if i else "root", CA)
        chain.insert(0, label)
    certificate(f"end-{count}", name("leaf"), chain[0], LEAF, owner="leaf")
    case("good" if count == 8 else "too_complex", "root", ",".join([f"end-{count}"] + chain))

# Signatures
certificate("damaged", name("leaf"), "root", LEAF, owner="leaf", damage="signature")
case("bad_signature", "root", "damaged")
certificate("changed", name("leaf"), "root", LEAF, owner="leaf", damage="name")
case("bad_signature", "root", "changed", "evil.example")
certificate("false-middle", "middle", "root", CA, owner="attacker", signer="attacker")
certificate("false-leaf", name("leaf"), "middle", LEAF, owner="attacker", signer="attacker")
case("bad_signature", "root", "false-leaf,false-middle")
case("bad_signature", "root", "false-leaf,middle")
certificate("false-root", "root", "root", CA, owner="attacker", signer="attacker")
case("bad_signature", "root", "false-leaf,false-middle,false-root")
case("good", "false-root,root", "direct")  # the same name
case("good", "root", "leaf,false-middle,middle")
# Two that have signed each other
certificate("cross-a", "cross-a", "cross-b", CA)
certificate("cross-b", "cross-b", "cross-a", CA)
certificate("cross-leaf", name("leaf"), "cross-a", LEAF, owner="leaf")
case("unknown_issuer", "root", "cross-leaf,cross-a,cross-b")
certificate("cross-b-root", "cross-b", "root", CA)
case("good", "root", "cross-leaf,cross-a,cross-b,cross-b-root")
# Very many ways
ways = []
for level in range(6):
    for i in range(4):
        certificate(f"way-{level}-{i}", f"way-{level}", f"way-{level + 1}", CA, until=f"2120010100000{i}Z")
        ways.append(f"way-{level}-{i}")
certificate("way-leaf", name("leaf"), "way-0", LEAF, owner="leaf")
case("too_complex", "root", ",".join(["way-leaf"] + ways))

# Kinds of keys and signatures
key("rsa-root", "rsa2048"), key("rsa-4096", "rsa4096"), key("rsa-leaf", "rsa2048"), key("rsa-weak", "rsa1024")
key("p384", "P-384"), key("p521", "P-521"), key("ed25519", "ed25519")
for label in "rsa-root", "rsa-4096", "rsa-weak":
    certificate(label, label, label, CA, algorithm="rsa-sha256")
certificate("old-rsa-root", "rsa-root", "rsa-root", CA, algorithm="rsa-sha1")
for algorithm in algorithms:
    form, digest = algorithm.split("-")
    if form != "ecdsa" and digest != "sha1":
        certificate(f"by-{algorithm}", name("leaf"), "rsa-root", LEAF, owner="rsa-leaf", algorithm=algorithm)
        case("good", "rsa-root", f"by-{algorithm}")
        case("good", "old-rsa-root", f"by-{algorithm}")
certificate("by-rsa-4096", name("leaf"), "rsa-4096", LEAF, owner="leaf", algorithm="rsa-sha256")
case("good", "rsa-4096", "by-rsa-4096")
certificate("by-rsa-sha1", name("leaf"), "rsa-root", LEAF, owner="leaf", algorithm="rsa-sha1")
case("weak", "rsa-root", "by-rsa-sha1")
certificate("by-rsa-weak", name("leaf"), "rsa-weak", LEAF, owner="leaf", algorithm="rsa-sha256")
case("bad_signature", "rsa-weak", "by-rsa-weak")
certificate("p384", "p384", "p384", CA, algorithm="ecdsa-sha384")
for digest in "sha256", "sha384", "sha512":
    certificate(f"by-p384-{digest}", name("leaf"), "p384", LEAF, owner="p384", algorithm=f"ecdsa-{digest}")
    case("good", "p384", f"by-p384-{digest}")
    certificate(f"by-p256-{digest}", name("leaf"), "root", LEAF, owner="leaf", algorithm=f"ecdsa-{digest}")
    case("good", "root", f"by-p256-{digest}")
certificate("by-sha1", name("leaf"), "root", LEAF, owner="leaf", algorithm="ecdsa-sha1")
case("weak", "root", "by-sha1")
certificate("p521", "p521", "p521", CA)
certificate("by-p521", name("leaf"), "p521", LEAF, owner="leaf")
case("weak", "p521", "by-p521")
certificate("with-p521", name("leaf"), "root", LEAF, owner="p521")
case("weak", "root", "with-p521")
certificate("with-ed25519", name("leaf"), "root", LEAF, owner="ed25519")
case("weak", "root", "with-ed25519")
for label, algorithm in [("pss-other-mask", pss_algorithm("sha256", mask="sha384")), ("pss-other-salt", pss_algorithm("sha256", salt=20)),
                         ("pss-default", seq(oid("1.2.840.113549.1.1.10"), seq())), ("pss-none", seq(oid("1.2.840.113549.1.1.10")))]:
    certificate(label, name("leaf"), "rsa-root", LEAF, owner="leaf", algorithm="pss-sha256", inner=algorithm)
    case("weak", "rsa-root", label)

# A certificate of a server that is trusted directly
certificate("own", name("own"), name("own"), LEAF, signer="own", owner="own")
certificate("own-2", name("own"), name("own"), LEAF, signer="own", owner="own")
case("good", "own", "own")
case("unknown_issuer", "own-2", "own")
case("wrong_name", "own", "own", "other.example")
case("expired", "own", "own", now=NOW + 86400 * 365 * 100)

# Constraints for names
tree = {
    "only-example": dict(permitted=[dns("good.example")]),
    "only-below": dict(permitted=[dns(".good.example")]),
    "only-other": dict(permitted=[dns("other.example"), dns("d.example")]),
    "not-example": dict(excluded=[dns("good.example")]),
    "not-below": dict(excluded=[dns("www.good.example")]),
    "nothing": dict(excluded=[dns("")]),
    "only-address": dict(permitted=[ip(192, 0, 2, 0, 255, 255, 255, 0)]),
    "not-address": dict(excluded=[ip(192, 0, 2, 0, 255, 255, 255, 0)]),
    "only-mail": dict(permitted=[value(0x81, b"good.example")]),
    "only-directory": dict(permitted=[value(0xA4, name("x"))], critical=False),
    "not-ipv6": dict(excluded=[ip(*[0] * 32)]),
}
for label, options in tree.items():
    certificate(label, "middle", "root", CA + [constraints(**options)])
for label, entries in {"c-name": [dns("good.example")], "c-below": [dns("www.good.example")], "c-star": [dns("*.good.example")],
                       "c-address": [ip(192, 0, 2, 7)], "c-both": [dns("good.example"), dns("d.example")],
                       "c-similar": [dns("notgood.example")]}.items():
    certificate(label, name("leaf"), "middle", [names(*entries)], owner="leaf")


def constrained(authority, leaf, host, expected):
    case(expected, "root", f"{leaf},{authority}", host)
    case(expected, authority, leaf, host)  # also for a root


YES, NO = "good", "forbidden_name"
for authority, name_, below, star, address, both, similar in [
        ("only-example", YES, YES, YES, YES, NO, NO),
        ("only-below", NO, YES, YES, YES, NO, NO),
        ("only-other", NO, NO, NO, YES, NO, NO),
        ("not-example", NO, NO, NO, YES, NO, YES),
        ("not-below", YES, NO, NO, YES, YES, YES),
        ("nothing", NO, NO, NO, YES, NO, NO),
        ("only-address", YES, YES, YES, YES, YES, YES),
        ("not-address", YES, YES, YES, NO, YES, YES),
        ("only-mail", YES, YES, YES, YES, YES, YES),
        ("only-directory", YES, YES, YES, YES, YES, YES),
        ("not-ipv6", YES, YES, YES, YES, YES, YES)]:
    constrained(authority, "c-name", "good.example", name_)
    constrained(authority, "c-below", "www.good.example", below)
    constrained(authority, "c-star", "www.good.example", star)
    constrained(authority, "c-address", "192.0.2.7", address)
    constrained(authority, "c-both", "good.example", both)
    constrained(authority, "c-similar", "notgood.example", similar)
constrained("not-below", "c-star", "ftp.good.example", YES)
# Also for what is further down
certificate("c-lower-leaf", name("leaf"), "lower", [names(dns("good.example"))], owner="leaf")
case("forbidden_name", "root", "c-lower-leaf,lower,not-example")
case("good", "root", "c-lower-leaf,lower,only-example")
case("good", "root", "leaf,not-example,middle")  # another way

# Names of authorities in another form
certificate("root-printable", name("ROOT", 0x13), name("ROOT", 0x13), CA, signer="root", owner="root")
case("good", "root-printable", "direct")
certificate("root-other", name("root", 0x1E), name("root", 0x1E), CA, signer="root", owner="root")
case("unknown_issuer", "root-other", "direct")
certificate("root-longer", name("root") [:0] + seq(name("root")[2:], value(0x31, seq(oid("2.5.4.3"), value(0x0C, b"x")))),
            "root", CA, signer="root", owner="root")
case("unknown_issuer", "root-longer", "direct")

# Extensions that are not known
certificate("harmless", name("leaf"), "root", LEAF + [extension("1.2.3.4", b"anything"), extension("2.5.29.32", seq(), True)],
            owner="leaf")
case("good", "root", "harmless")
options_expected.append("unsupported")
malformed("critical", extensions=LEAF + [extension("1.2.3.4", b"anything", True)])
options_expected.append("unsupported")
malformed("critical-policy", extensions=LEAF + [extension("2.5.29.36", seq(), True)])

# What cannot be read
malformed("trailing", after=b"\0")
malformed("empty-names", extensions=[names()])
malformed("bad-names", extensions=[extension("2.5.29.17", seq(value(0x82, b"x"), b"\x82\x7f"))])
malformed("universal-name", extensions=[names(value(0x0C, b"good.example"))])
malformed("twice", extensions=LEAF + LEAF[-1:])
malformed("twice-basic", extensions=[basic(), basic(False)])
malformed("after-value", extensions=[extension("2.5.29.19", seq() + b"\0")])
malformed("wide-sequence", extensions=[seq(oid("2.5.29.19"), octets(b"\x30\x05\1\1\xff"))])
malformed("odd-boolean", extensions=[extension("2.5.29.19", seq(value(1, b"\1")))])
malformed("negative-limit", extensions=[extension("2.5.29.19", seq(boolean(True), value(2, b"\xff")))])
malformed("long-limit", extensions=[extension("2.5.29.19", seq(boolean(True), value(2, b"\0\1")))])
malformed("huge-limit", extensions=[extension("2.5.29.19", seq(boolean(True), value(2, b"\1" + bytes(8))))])
malformed("empty-purposes", extensions=[purposes()])
malformed("empty-usage", extensions=[extension("2.5.29.15", value(3))])
malformed("empty-constraints", extensions=[extension("2.5.29.30", seq())])
malformed("empty-subtrees", extensions=[extension("2.5.29.30", seq(value(0xA0)))])
malformed("minimum", extensions=[extension("2.5.29.30", seq(value(0xA0, seq(dns("x"), value(0x80, b"\0")))))])
malformed("short-mask", extensions=[constraints([ip(1, 2, 3, 4)])])
malformed("no-extensions", raw_extensions=value(0xA3, seq()))
malformed("extensions-in-2", version=2)
malformed("version-4", version=4)
malformed("version-1-with-extensions", version=1)
malformed("two-algorithms", outer=algorithms["ecdsa-sha384"])
malformed("month", since="201301000000Z")
malformed("day", since="210229000000Z")
malformed("hour", since="200101240000Z")
malformed("no-zone", since="2001010000000")
malformed("offset", since="20200101000000+")
malformed("no-key", spki=seq(seq(oid("1.2.840.113549.1.1.1"), NULL), bits(b"")))
malformed("negative-modulus", spki=seq(seq(oid("1.2.840.113549.1.1.1"), NULL), bits(seq(value(2, b"\x80" * 256), integer(3)))))
malformed("unused-bits", spki=seq(seq(oid("1.2.840.113549.1.1.1"), NULL), bits(seq(integer(99), integer(3)), 1)))
malformed("other-extensions", raw_extensions=b"\0\0")

with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "certificates.cpp"), "w") as file:
    file.write("// Written by make-certificates.py.\n//\n"
               "//   certificate <name> <DER>\n"
               "//   case good|<error> <host|-> <seconds since 1970> <roots|-> <chain, the server first>\n"
               "//   refused <error> <name>      this certificate cannot be read\n"
               "import core;\n\ncore::Str certificates() {\n    return\n")
    for line in lines:
        pieces = [line[i:i + 92] for i in range(0, len(line), 92)]
        for i, piece in enumerate(pieces):
            piece = piece.replace("\\", "\\\\")
            file.write('        "' + piece + ("\\n" if i == len(pieces) - 1 else "") + '"\n')
    file.write("        ;\n}\n")
print(sum(line.startswith("certificate") for line in lines), "certificates,",
      sum(not line.startswith("certificate") for line in lines), "cases")
