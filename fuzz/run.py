#!/usr/bin/env python3
# Feeds changed input to everything that reads data from outside, and looks for crashes and wrong
# results. docs/fuzzing.md describes it. Only for macOS, and needs LLVM with libFuzzer.
#
#   fuzz/run.py [--seconds <n>] [target...]     all targets at the same time; 60 seconds
#   fuzz/run.py --replay <file> <target>        once, with this input
#
# CXX_TOOL selects the cxx program. Everything is in fuzz/build: the inputs that are worth keeping in
# `corpus`, and those that fail in `found`.
import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys
import zipfile

here = pathlib.Path(__file__).resolve().parent
root = here.parent
build = here / "build"
tree = build / "tree"  # a copy of the sources, with some changes
targets = ["json", "toml", "zone", "regex", "url", "http", "server", "zlib", "x509", "crypto", "tls", "tls-server", "archive", "tool"]


# The copy


def change(file, old, new, count=1):
    """Replaces a part of a source file in the copy. It must be there, so that no change is lost."""
    text = (tree / file).read_text()
    changed, found = re.subn(old, new, text)
    if found != count:
        sys.exit(f"error: {file} has changed: {found} places instead of {count} for {old}")
    (tree / file).write_text(changed)


def make_tree():
    shutil.rmtree(tree, ignore_errors=True)
    names = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "packages", "tool"], cwd=root, check=True,
                           stdout=subprocess.PIPE, text=True).stdout.splitlines()
    for name in names:
        if re.match(r"(packages/[^/]+|tool)/(src/|cxx.toml)", name) and (root / name).exists():
            (tree / name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy(root / name, tree / name)
    shutil.copytree(here / "src", tree / "fuzz/src")
    shutil.copy(here / "cxx.toml", tree / "fuzz/cxx.toml")
    with open(tree / "fuzz/src/main.cpp", "a") as file:  # `certificates`
        file.write((root / "packages/x509/tests/certificates.cpp").read_text().replace("import core;", ""))
        file.write((root / "packages/tls/tests/identities.cpp").read_text().replace("import core;", ""))  # `first_chain_pem`
    for name in "lookup.cpp", "tcp.cpp", "tcp.cppm":
        shutil.copy(here / "net" / name, tree / "packages/net/src" / name)
    (tree / "fuzz/workspace.toml").write_text('directories = ["../packages", ".."]\n')

    # libFuzzer is written in C++ too, and needs its own `new` and `delete`.
    (tree / "packages/alloc/src/new.cpp").write_text("module alloc;\n")

    # Otherwise nothing would get past the first signature. These copies are never used for anything else.
    # All random bytes are the same, so that an input always does the same.
    change("packages/sys/src/system.macos.cpp", r"(?s)(void random_bytes\([^)]*\) \{\n).*?\n\}", r"\1    __builtin_memset(buffer.data(), 0x42, buffer.size());\n}")
    change("packages/crypto/src/signature.cpp", r"(?m)^(bool verify_\w+\([^{]*\{\n)",
           r"\1    if (fuzz_accepts_signatures)\n        return !signature.is_empty() && signature[signature.size() - 1] != 0xff;\n", 3)
    change("packages/crypto/src/signature.cpp", r"(?m)^namespace crypto \{$", "extern \"C\" {\nbool fuzz_accepts_signatures = true;\n}\n\nnamespace crypto {")
    # Nothing is encrypted, and the tag can be anything.
    change("packages/crypto/src/cipher.cpp", r"(void Cipher::seal\((?s:.*?))    encrypt\(nonce.data\(\), data\);\n.*\n", r"\1    __builtin_memset(tag.data(), 0, tag.size());\n")
    change("packages/crypto/src/cipher.cpp", r"(?s)(bool Cipher::open\(.*?        return false;\n).*?\n\}", r"\1    return true;\n}")
    change("packages/tls/src/negotiation.cpp", r"!crypto::is_same_secret\(message->body, expected.bytes\(\)\)", "message->body.size() != expected.size()")
    for version, size in ("12", "sizeof expected"), ("13", "expected.size()"):
        change(f"packages/tls/src/handshake_{version}.cpp", r"!crypto::is_same_secret\(message->body, expected[^)]*?(\(\))?\)", f"message->body.size() != {size}")


def find_llvm():
    for directory in os.environ.get("CXX_LLVM"), "/opt/homebrew/opt/llvm/bin", "/usr/local/opt/llvm/bin":
        if directory and os.path.exists(os.path.join(directory, "clang++")):
            return directory
    sys.exit("error: LLVM is not found; CXX_LLVM can name its directory 'bin'")


def compile_tree(llvm):
    """Uses a compiler that adds what libFuzzer needs to all commands."""
    resources = subprocess.run([f"{llvm}/clang++", "-print-resource-dir"], check=True, stdout=subprocess.PIPE, text=True).stdout.strip()
    runtime = f"{resources}/lib/darwin/libclang_rt.fuzzer_no_main_osx.a"
    if not os.path.exists(runtime):
        sys.exit(f"error: there is no '{runtime}'")
    wrapper = build / "llvm"
    wrapper.mkdir(parents=True, exist_ok=True)
    (wrapper / "clang++").write_text(f"""#!/bin/bash
case " $* $(cat $(printf '%s\\n' "$@" | sed -n 's/^@//p') /dev/null)" in
    *" --version"* | *" -print"*) exec {llvm}/clang++ "$@" ;;
    *" -c "* | *" -c"$'\\n'* | *$'\\n'-c$'\\n'*) exec {llvm}/clang++ "$@" -fsanitize=fuzzer-no-link ;;
    *) exec {llvm}/clang++ "$@" {runtime} -lc++ ;;
esac
""")
    (wrapper / "clang-scan-deps").write_text(f'#!/bin/bash\nexec {llvm}/clang-scan-deps "$@"\n')
    for name in "clang++", "clang-scan-deps":
        (wrapper / name).chmod(0o755)
    cxx = os.environ.get("CXX_TOOL", str(root / "tool/build/cxx"))
    environment = {**os.environ, "CXX_LLVM": str(wrapper), "CXX_HOME": str(build / "home")}
    result = subprocess.run([cxx, "build", "--release", "--sanitize", "address,undefined"], cwd=tree / "fuzz", env=environment)
    if result.returncode:
        sys.exit(result.returncode)
    return tree / "fuzz/build/release-address-undefined/fuzz"


# Inputs to begin with


n16 = lambda n: n.to_bytes(2, "big")
block = lambda size, *parts: len(b"".join(parts)).to_bytes(size, "big") + b"".join(parts)
message = lambda type, *parts: bytes([type]) + block(3, *parts)
random = b"\x42" * 32  # see make_tree


def certificates():
    text = re.sub(r'"\s*\n\s*"', "", (root / "packages/x509/tests/certificates.cpp").read_text())
    known = {name: bytes.fromhex(data) for name, data in re.findall(r"certificate (\S+) ([0-9a-f]+)", text)}
    chains = {chain for chain in re.findall(r"case \S+ \S+ \S+ \S+ ([\w,-]+)", text) if all(name in known for name in chain.split(","))}
    return known, sorted(chains)


def tls_seeds(known):
    """What a server sends, for both versions and all ciphers, without the encryption."""
    chain = [known["leaf"], known["middle"]]
    plain = lambda type, data: bytes([type, 3, 3]) + block(2, data)
    share = n16(29) + block(2, b"\x09" + bytes(31))
    hello = lambda suite, extensions, random=b"\x17" * 32: message(
        2, n16(0x0303), random, block(1, b"\x42" * 32), n16(suite), b"\0", block(2, *(n16(type) + block(2, data) for type, data in extensions)))
    signature = n16(0x0403) + block(2, bytes(70))
    for suite in 0x1301, 0x1302, 0x1303:
        size = 48 if suite == 0x1302 else 32
        sealed = lambda type, data: plain(23, data + bytes([type]) + bytes(16))
        flight = [message(8, block(2, n16(0) + n16(0), n16(16) + block(2, block(2, block(1, b"http/1.1"))))),
                  message(11, b"\0", block(3, *(block(3, c) + n16(0) for c in chain))), message(15, signature), message(20, bytes(size))]
        retry = hello(suite, [(43, n16(0x0304)), (44, block(2, b"a cookie"))], bytes.fromhex(
            "cf21ad74e59a6111be1d8c021e65b891c2a211167abb8c5e079e09e2c8a8339c"))
        start = plain(22, hello(suite, [(43, n16(0x0304)), (51, share)]))
        end = (sealed(22, message(4, bytes(8), block(1, b"n"), block(2, b"ticket"), n16(0))) + sealed(23, b"data" * 10) +
               sealed(22, message(24, b"\1")) + sealed(23, b"more") + sealed(21, b"\1\0"))
        yield f"13-{suite:x}", b"\1" + start + plain(20, b"\1") + b"".join(sealed(22, m) for m in flight) + end
        yield f"13-{suite:x}-one", b"\1" + start + sealed(22, b"".join(flight)) + end
        request = message(13, block(1), block(2, n16(13) + block(2, block(2, n16(0x0403)))))
        yield f"13-{suite:x}-retry", b"\1" + plain(22, retry) + start + sealed(22, b"".join([flight[0], request, *flight[1:]])) + end
    for suite in 0xCCA9, 0xC02B, 0xC02C:
        extra = b"" if suite == 0xCCA9 else bytes(8)
        sealed = lambda type, data: plain(type, extra + data + bytes(16))
        flight = [hello(suite, [(0xFF01, b"\0"), (23, b""), (11, b"\1\0"), (16, block(2, block(1, b"http/1.1")))]),
                  message(11, block(3, *(block(3, c) for c in chain))),
                  message(12, b"\3" + n16(29) + block(1, b"\x09" + bytes(31)), signature), message(14)]
        end = plain(20, b"\1") + sealed(22, message(20, bytes(12))) + sealed(22, message(0)) + sealed(23, b"data" * 10) + sealed(21, b"\1\0")
        yield f"12-{suite:x}", b"\1" + b"".join(plain(22, m) for m in flight) + end
        yield f"12-{suite:x}-one", b"\1" + plain(22, b"".join(flight)) + end


def tls_client_seeds():
    """What a client sends, for all ciphers and groups, without the encryption."""
    plain = lambda type, data: bytes([type, 3, 1]) + block(2, data)
    sealed = lambda type, data: bytes([23, 3, 3]) + block(2, data + bytes([type]) + bytes(16))
    points = {23: bytes.fromhex("046b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c2964fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5"),
              24: bytes.fromhex("04aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7"
                                "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f"),
              29: b"\x09" + bytes(31), 4588: bytes(1184) + b"\x09" + bytes(31)}
    for suite in 0x1301, 0x1302, 0x1303:
        for group, key in points.items():
            def hello(shares, more=b""):
                extension = lambda type, data: n16(type) + block(2, data)
                return message(1, n16(0x0303), random, block(1, b"s" * 32), block(2, n16(0x0A0A) + n16(suite)), block(1, b"\0"), block(
                    2, extension(0, block(2, b"\0" + block(2, b"first.example"))), extension(43, block(1, n16(0x0304))), extension(10, block(2, n16(group) + n16(30))),
                    extension(13, block(2, n16(0x0403) + n16(0x0503))), extension(51, block(2, shares)), extension(16, block(2, block(1, b"h2") + block(1, b"b"))), more))
            share = n16(group) + block(2, key)
            size = 48 if suite == 0x1302 else 32
            end = (plain(20, b"\1") + sealed(22, message(20, bytes(size))) + sealed(23, b"data" * 10) + sealed(22, message(24, b"\1")) +
                   sealed(23, b"more") + sealed(21, b"\1\0"))
            yield f"{suite:x}-{group}", plain(22, hello(share)) + end
            yield f"{suite:x}-{group}-again", plain(22, hello(b"")) + plain(22, hello(share)) + end
            yield f"{suite:x}-{group}-early", plain(22, hello(share, n16(42) + n16(0))) + bytes([23, 3, 3]) + block(2, bytes(40)) + end


def archive_seed(method, files):
    import io
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w", method) as archive:
        for name, contents in files:
            info = zipfile.ZipInfo("p-1.0.0/" + name)
            info.compress_type = zipfile.ZIP_STORED if name.endswith("/") or not name else method
            info.external_attr = (0o40755 if info.compress_type != method or not name else 0o100644) << 16
            archive.writestr(info, contents)
    return data.getvalue()


def seeds():
    """Yields the target, a name and the data."""
    import gzip
    import zlib
    known, chains = certificates()
    repository = [root / name for name in subprocess.run(["git", "ls-files", "*.toml", "*.json", "*.cpp"], cwd=root, check=True,
                                                         stdout=subprocess.PIPE, text=True).stdout.splitlines()]
    for file in repository:
        name, data = str(file.relative_to(root)).replace("/", "-"), file.read_bytes()
        if file.suffix == ".toml":
            yield "toml", name, data
            yield "tool", name, b"\0" + data
            yield "tool", name + "-4", b"\4" + data
        if file.suffix == ".json":
            yield "json", name, data[:3000]
            yield "tool", name, b"\3" + data
    yield "toml", "all", (b'a.b = 1_0.5e3\nc = [0x1f, 0o7, 0b1, inf, nan, true]\nd = 2026-12-31T18:30:05.25+02:00\ne = 2026-12-31 18:30\n'
                          b'f = 18:30:05\ng = """\na\\\n  b\\x41""""\nh = \'\'\'x\'\'\'\ni = {j.k = 1, l = "\\u00e9",\n}\n[[m.n]]\n[m.n.o]\np = 2026-12-31\n')
    yield "json", "all", b'{"a": [1, -2.5e+3, true, false, null], "b": {"c": "x\\n\\u00e9\\ud83d\\ude00\\/"}, "d": [], "e": {}}'
    version = b'[[version]]\nversion = "0.1.0"\nchecksum = "sha256:' + b"a" * 64 + b'"\nyanked = false\ndependencies = { core = "0.1", io = "0.2.1" }\n'
    yield "tool", "index", b"\1" + version + version.replace(b"0.1.0", b"0.2.0")
    yield "tool", "lock", (b'\2format = 1\nrequirements = ["core 0.1"]\n[[package]]\nname = "core"\nversion = "0.1.0"\nchecksum = "sha256:' + b"a" * 64 +
                           b'"\n[[package]]\nname = "io"\nversion = "0.1.0"\ngit = "https://x.example/y"\ntag = "v1"\ncommit = "' + b"b" * 40 + b'"\n')
    for number, text in enumerate([b"https://example.com:8443/a/./b/../c?d#e", b"http://[2001:db8::1]:80/%20", b"../x//y", b"//h/a", b"?q"]):
        yield "url", str(number), text
    for number, text in enumerate([
            b"HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhelloHTTP/1.1 404 No\r\nContent-Length: 2\r\n\r\nno", b"HTTP/1.0 200 OK\r\n\r\nhello\xffHTTP/1.1 204 No\r\n\r\n",
            b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0006;x=y\r\n world\r\n0\r\nA: b\r\n\r\n",
            b"HTTP/1.1 302 Found\r\nLocation: /b?c\r\nContent-Length: 4\r\n\r\ngoneHTTP/1.1 308 Moved\r\nLocation: http://x/../d\r\n\r\n\xffHTTP/1.1 200 OK\r\nConnection: close\r\n\r\nx",
            b"HTTP/1.1 100 Continue\r\nA: b\r\n\r\nHTTP/1.1 103 Early\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nx"]):
        yield "http", str(number), text
    for number, text in enumerate([
            b"GET /a%20b?a=c+d HTTP/1.1\r\nHost: a\r\n\r\nHEAD http://b/c HTTP/1.1\r\nHost: a\r\nConnection: close\r\n\r\n",
            b"POST /x HTTP/1.1\r\nHost: a\r\nContent-Length: 3\r\nExpect: 100-continue\r\n\r\nabc\r\nGET / HTTP/1.0\r\nConnection: keep-alive\r\n\r\nGET / HTTP/1.0\r\n\r\n",
            b"POST /x HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\n\r\n5;a=b\r\nhello\r\n00a\r\n0123456789\r\n0\r\nA: b\r\n\r\nOPTIONS * HTTP/1.1\r\nHost:\r\n\r\n"]):
        for choice in range(6):
            yield "server", f"{number}-{choice}", bytes([choice]) + text
    for number, (pattern, text) in enumerate([(b"(a|b)*c", b"xabac"), (b"\\b(\\w+)\\s+[^\\d]{1,3}?$", b"one two  three"), (b"(?im)^x?(?:\xc3\xa9|[a-z]+)$", b"xA\nb"),
                                              (b"(?:(a*)|\\B)*b", b"aab"), (b"[\\x{100}-\\x{10ffff}]+", "a\u20ac\U0001f600".encode())]):
        yield "regex", str(number), pattern + b"\0" + text
    times = b"\x80\0\0\0" + b"\0\0\0\0", b"\xff" * 7 + b"\0" + b"\0" * 8
    for number, rule in enumerate([b"CET-1CEST,M3.5.0,M10.5.0/3", b"<-02>2<-01>,M3.5.0/-1,M10.5.0/0", b"XXX3EDT4,0/0,J365/23", b"EST5EDT", b""]):
        file = b"".join(b"TZif2" + bytes(15) + b"".join(n.to_bytes(4, "big") for n in (0, 0, 0, 2, 2, 8)) + time + b"\1\0" +
                        b"\0\0\x0c\x88\0\0" + b"\0\0\x1c\x20\1\4" + b"LMT\0SUM\0" for time in times)
        yield "zone", f"file-{number}", b"\0" * 8 + file + b"\n" + rule + b"\n"
        yield "zone", f"rule-{number}", b"\1" * 8 + rule
    packer = zlib.compressobj(9, zlib.DEFLATED, 31)
    packed = packer.compress(b"hello " * 50) + packer.flush()
    for number, (size, body) in enumerate([(b"Content-Length: %d" % len(packed), packed),
                                           (b"Transfer-Encoding: chunked", b"%x\r\n%b\r\n0\r\n\r\n" % (len(packed), packed))]):
        text = b"HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\n" + size + b"\r\n\r\n" + body
        for end in b"", b"\xff":  # with and without compression
            yield "http", f"gzip-{number}-{len(end)}", text + end
    texts = [b"", b"hello hello hello hello", bytes(range(256)) * 3, (root / "README.md").read_bytes()[:6000]]
    for number, text in enumerate(texts):
        for level in 1, 6, 9:
            for strategy in zlib.Z_DEFAULT_STRATEGY, zlib.Z_FIXED:
                for kind, bits in (0, -15), (1, 15), (2, 31):
                    packer = zlib.compressobj(level, zlib.DEFLATED, bits, 8, strategy)
                    yield "zlib", f"{number}-{level}-{strategy}-{kind}", bytes([(kind, kind + 24, kind + 3)[level % 3]]) + packer.compress(text) + packer.flush()
    yield "zlib", "header", b"\x20" + b"\x1f\x8b\x08\x1e" + bytes(6) + b"\2\0xxname\0note\0" + b"\0\0" + b"\3\0" + bytes(8)
    import base64
    for chain in chains:
        ders = [known[name] for name in chain.split(",")]
        yield "x509", chain[:100], b"\0" + b"".join(block(2, der) for der in ders)
    for name, der in known.items():
        yield "x509", "self-" + name, b"\2" + block(2, der) + block(2, known["root"])
    pem = b"-----BEGIN CERTIFICATE-----\n" + base64.encodebytes(known["root"]) + b"-----END CERTIFICATE-----\n"
    yield "x509", "pem", b"\3" + pem + b"text\n" + pem
    for number, key in enumerate(re.findall(r"-----BEGIN (?:EC )?PRIVATE KEY-----.*?-----END (?:EC )?PRIVATE KEY-----\n",
                                            (root / "packages/x509/tests/key.cpp").read_text(), re.S)):
        yield "x509", f"key-{number}", b"\3" + key.encode()
    for name, data in tls_seeds(known):
        yield "tls", name, data
    for name, data in tls_client_seeds():
        yield "tls-server", name, data
    text = re.sub(r'"\s*\n\s*"', "", (root / "packages/crypto/tests/vectors.cpp").read_text())
    kinds, sizes = ["p256", "p384", "pkcs1", "pss"], {64: 0, 96: 1, 128: 2}
    for number, (kind, key, exponent, digest, signature) in enumerate(re.findall(r"(?:good|bad) (\w+) \w+ (\w+) ([\w-]+) (\w+) (\w+)", text)):
        key, exponent = bytes.fromhex(key), bytes.fromhex(exponent.replace("-", "000000"))
        if len(exponent) == 3 and len(digest) in sizes:
            yield "crypto", f"{kind}-{number}", (bytes([kinds.index(kind) + 8 * sizes[len(digest)]]) + n16(len(key)) + key + exponent +
                                                 bytes.fromhex(digest) + bytes.fromhex(signature))
    for number, (group, secret, other) in enumerate(re.findall(r"(x25519|p256|p384|x25519_mlkem768) ([0-9a-f]{64,192}) ([0-9a-f]{64,2240}) ", text)):
        yield "crypto", f"{group}-{number}", bytes([4 + ["x25519", "p256", "p384", "x25519_mlkem768"].index(group)]) + bytes.fromhex(secret) + bytes.fromhex(other)
    for method in zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED:
        for number, files in enumerate([[("cxx.toml", b"x")], [("", b""), ("src/", b""), ("src/lib.cppm", b"hello " * 20), ("a/b/c", b"")]]):
            yield "archive", f"{method}-{number}", archive_seed(method, files)


words = {
    "regex": ["(?i)", "(?m)", "(?:", "(?<a>", "{2,3}", "{2,}", "*?", "[^", "[[:alpha:]]", "\\\\b", "\\\\B", "\\\\A", "\\\\z", "\\\\w", "\\\\D", "\\\\x{e9}", "\\x00", "|", "^", "$"],
    "zone": ["TZif2", "M3.5.0", ",M10.5.0/3", ",J60", "<+03>-3", "/-1", ":30"],
    "json": ['{"', '":', "[]", "{}", "null", "true", "\\\\u", "\\\\ud800", "1e5"],
    "toml": ["[[", "]]", '\\"\\"\\"', "'''", "0x", "1979-05-27T07:32:00Z", "inf", " = ", "\\\\\\x0a", "\\\\U", "{", "\\x0d\\x0a"],
    "http": ["HTTP/1.1 200 OK\\x0d\\x0a", "Content-Length: ", "Transfer-Encoding: chunked\\x0d\\x0a", "Location: ", "\\x0d\\x0a\\x0d\\x0a", "Connection: close", "Content-Encoding: gzip\\x0d\\x0a"],
    "server": ["GET / HTTP/1.1\\x0d\\x0a", "Host: a\\x0d\\x0a", "Content-Length: ", "Transfer-Encoding: chunked\\x0d\\x0a", "\\x0d\\x0a\\x0d\\x0a", "Connection: ", "%2e", "/../"],
    "tool": ["[package]\\x0a", "[dependencies]\\x0a", "[dev-dependencies]\\x0a", "[features]\\x0a", "[profile.", "[target.", "path = ", "git = ", "[[version]]\\x0a",
             "[[package]]\\x0a", "version = ", "checksum = ", "yanked = ", "{ version = ", '\\"', "rules", "provides", "requires", "logical-name", "primary-output"],
    "archive": ["PK\\x01\\x02", "PK\\x03\\x04", "PK\\x05\\x06", "p-1.0.0/", "../"],
}
largest = {"regex": 300, "zlib": 4000, "tls": 8000, "tls-server": 4000, "x509": 8000, "archive": 8000, "crypto": 3000}


def start(program, llvm, target, options, name):
    """Starts it in a sandbox that is stopped if it writes to another place, or uses the network."""
    work = build / "work" / name
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    places = " ".join(f'(subpath "{place}")' for place in (work, build / "corpus", build / "found"))
    profile = ("(version 1)(allow default)(deny network*)(deny file-write* (with send-signal SIGKILL))"
               f'(allow file-write* {places} (literal "/dev/null") (literal "/dev/dtracehelper") (literal "/dev/tty"))')
    environment = {"PATH": "/usr/bin:/bin", "ASAN_SYMBOLIZER_PATH": f"{llvm}/llvm-symbolizer", "TMPDIR": str(work),
                   "UBSAN_OPTIONS": "print_stacktrace=1"}
    log = open(build / "work" / f"{name}.log", "w")
    return subprocess.Popen(["/usr/bin/sandbox-exec", "-p", profile, program, target, *options], cwd=work, env=environment, stdout=log, stderr=log)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--seconds", type=int, default=60)
    parser.add_argument("--replay")
    parser.add_argument("target", nargs="*")
    arguments = parser.parse_args()
    for name in arguments.target:
        if name not in targets:
            sys.exit(f"error: there is no target '{name}'; they are {', '.join(targets)}")
    if sys.platform != "darwin":
        sys.exit("error: this works only on macOS")
    replayed = pathlib.Path(arguments.replay).resolve() if arguments.replay else None
    llvm = find_llvm()
    make_tree()
    program = compile_tree(llvm)
    for directory in "corpus", "found":
        for name in targets:
            (build / directory / name).mkdir(parents=True, exist_ok=True)
    for target, name, data in seeds():
        (build / "corpus" / target / f"seed-{name}").write_bytes(data)
    if replayed:
        if len(arguments.target) != 1:
            sys.exit("error: --replay needs one target")
        process = start(program, llvm, arguments.target[0], [str(replayed)], "replay")
        process.wait()
        print((build / "work/replay.log").read_text())
        sys.exit(process.returncode != 0)

    running = {}
    for name in arguments.target or targets:
        options = [f"-max_total_time={arguments.seconds}", "-timeout=10", "-rss_limit_mb=2048", "-print_final_stats=1", "-use_value_profile=1",
                   f"-max_len={largest.get(name, 3000)}", f"-artifact_prefix={build}/found/{name}/"]
        if name in words:
            (build / "work").mkdir(exist_ok=True)
            dictionary = build / "work" / f"{name}.dict"
            dictionary.write_text("".join(f'"{word}"\n' for word in words[name]))
            options.append(f"-dict={dictionary}")
        running[name] = start(program, llvm, name, [*options, str(build / "corpus" / name)], name)
    failed = 0
    for name, process in running.items():
        process.wait()
        log = (build / "work" / f"{name}.log").read_text(errors="replace")
        runs = re.search(r"number_of_executed_units: (\d+)", log)
        covered = re.findall(r" cov: (\d+)", log)
        print(f"{name:10} {runs[1] if runs else '?':>12} inputs, {covered[-1] if covered else '?':>6} places", end="")
        if process.returncode:
            failed += 1
            reason = re.search(r"(?m)^.*(?:panic: |runtime error: |ERROR: ).*$", log)
            file = re.search(r"Test unit written to (\S+)", log)
            print(f", FAILED with {process.returncode}: {reason[0] if reason else ''} {file[1] if file else ''}", end="")
        print()
    print(f"{len(running)} targets, {failed} failed; the logs are in {build}/work")
    sys.exit(failed > 0)


main()
