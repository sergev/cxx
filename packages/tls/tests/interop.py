#!/usr/bin/env python3
# Tests the package tls with real servers, and with one that breaks the rules.
#
#   packages/tls/tests/interop.py [filter]
#
# Needs OpenSSL 3. The client is examples/client.cpp. CXX_TOOL selects the cxx program.
#
# The second server is in this file: TLS 1.3 and 1.2, with one cipher and one group for the keys, in
# the simplest way. Each test changes something in what it sends. Real servers refuse to do that.
import concurrent.futures
import hashlib
import hmac
import os
import pathlib
import platform
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time

package = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
cxx = os.environ.get("CXX_TOOL", os.path.join(package, "../../tool/build/cxx"))
built = subprocess.run([cxx, "run", "--release", "--example", "client"], cwd=package, stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT)
if built.returncode:
    sys.exit(built.stdout.decode())
client = os.path.join(package, "build/example-release/client")
version = subprocess.run(["openssl", "version"], stdout=subprocess.PIPE).stdout.split()
if version[0] != b"OpenSSL" or version[1] < b"3":
    sys.exit("this needs OpenSSL 3 or later, and not LibreSSL")
directory = tempfile.mkdtemp()
os.chdir(directory)
HOST = "good.example"


def openssl(*arguments, data=b""):
    return subprocess.run(["openssl", *arguments], input=data, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                          check=True).stdout


# Certificates


def make_key(name, kind):
    options = ["RSA", "-pkeyopt", f"rsa_keygen_bits:{kind[3:]}"] if kind.startswith("rsa") else \
        ["EC", "-pkeyopt", f"ec_paramgen_curve:{kind}"]
    openssl("genpkey", "-algorithm", *options, "-out", f"{name}.key")


def make_certificate(name, issuer, host=HOST, days=3650, purpose="serverAuth", digest="sha256"):
    openssl("req", "-new", "-key", f"{name}.key", "-subj", f"/CN={name}", "-out", f"{name}.csr")
    with open(f"{name}.ext", "w") as file:
        file.write("basicConstraints=critical,CA:TRUE\n" if host is None else
                   f"subjectAltName={host if ':' in host else 'DNS:' + host}\nextendedKeyUsage={purpose}\n")
    signer = ["-key", f"{name}.key"] if issuer == name else ["-CA", f"{issuer}.pem", "-CAkey", f"{issuer}.key"]
    dates = ["-not_before", "20200101000000Z", "-not_after", "20200201000000Z"] if days < 0 else ["-days", str(days)]
    openssl("x509", "-req", "-in", f"{name}.csr", *signer, "-extfile", f"{name}.ext", *dates, f"-{digest}", "-out",
            f"{name}.pem")


for name, kind in [("root", "P-256"), ("middle", "P-256"), ("other-root", "P-256"), ("p256", "P-256"), ("p384", "P-384"),
                   ("rsa2048", "rsa2048"), ("rsa4096", "rsa4096"), ("wrong-host", "P-256"), ("old", "P-256"),
                   ("for-clients", "P-256"), ("unknown", "P-256"), ("address", "P-256")]:
    make_key(name, kind)
make_certificate("root", "root", None)
make_certificate("other-root", "other-root", None)
make_certificate("middle", "root", None)
for name in "p256", "p384", "rsa2048", "rsa4096":
    make_certificate(name, "middle")
make_certificate("wrong-host", "middle", "bad.example")
try:
    make_certificate("old", "middle", days=-1)
    has_old = True
except subprocess.CalledProcessError:  # needs OpenSSL 3.4
    has_old = False
make_certificate("for-clients", "middle", purpose="clientAuth")
make_certificate("unknown", "other-root")
make_certificate("address", "middle", "IP:127.0.0.1")
os.environ["SSL_CERT_FILE"] = os.path.join(directory, "root.pem")
os.environ.pop("CURL_CA_BUNDLE", None)
middle_der = openssl("x509", "-in", "middle.pem", "-outform", "DER")
leaf_der = {name: openssl("x509", "-in", f"{name}.pem", "-outform", "DER") for name in ("p256", "rsa2048", "unknown", "wrong-host", "address")}


def run_client(port, data=b"", host=HOST, mode=()):
    return subprocess.run([client, host, str(port), "127.0.0.1", *mode], input=data, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE, timeout=60)


# Real servers

page = os.urandom(300000) + b"the end"
with open("page", "wb") as file:
    file.write(page)


def with_openssl(options, check, key="p256", data=b"GET /page HTTP/1.0\r\n\r\n", host=HOST):
    def test():
        server = subprocess.Popen(["openssl", "s_server", "-accept", "127.0.0.1:0", "-cert", f"{key}.pem", "-key", f"{key}.key",
                                   "-cert_chain", "middle.pem", "-naccept", "1", "-WWW", *options], stdin=subprocess.DEVNULL,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        try:
            log = b""
            while b"ACCEPT" not in log:
                line = server.stdout.readline()
                if not line:
                    return f"the server does not start: {log.decode()}"
                log += line
            port = int(re.search(rb"ACCEPT [^\n]*:(\d+)", log)[1])
            drain = threading.Thread(target=server.stdout.read, daemon=True)
            drain.start()
            return check(run_client(port, data, host))
        finally:
            server.kill()
            server.wait()
    return test


def succeeds(*parts):
    def check(result):
        text = result.stderr.decode()
        if result.returncode or not result.stdout.endswith(b"\r\n\r\n" + page):
            return f"status {result.returncode}, {len(result.stdout)} bytes, {text}"
        missing = [part for part in parts if part not in text]
        return f"no {missing} in {text}" if missing else None
    return check


def fails(part):
    def check(result):
        text = result.stderr.decode()
        if result.returncode != 1 or result.stdout or not text.startswith("error: ") and "\nerror: " not in text:
            return f"status {result.returncode}, {len(result.stdout)} bytes, {text}"
        return None if part in text else f"no '{part}' in {text}"
    return check


tests = {}
names_13 = {"TLS_CHACHA20_POLY1305_SHA256": "ChaCha20-Poly1305", "TLS_AES_128_GCM_SHA256": "AES-128-GCM",
            "TLS_AES_256_GCM_SHA384": "AES-256-GCM"}
names_12 = {"CHACHA20-POLY1305": "ChaCha20-Poly1305", "AES128-GCM-SHA256": "AES-128-GCM", "AES256-GCM-SHA384": "AES-256-GCM"}
has_mlkem = b"X25519MLKEM768" in openssl("list", "-kem-algorithms")
if not has_mlkem:
    print("X25519MLKEM768 is not tested with OpenSSL, which needs version 3.5 for it")
for group in (["X25519MLKEM768"] if has_mlkem else []) + ["X25519", "P-256", "P-384"]:
    for suite, name in names_13.items():
        tests[f"openssl 1.3 {group} {name}"] = with_openssl(["-tls1_3", "-groups", group, "-ciphersuites", suite],
                                                            succeeds("TLS 1.3", name, f" {group},"))
    for suite, name in names_12.items() if group != "X25519MLKEM768" else ():
        for key, kind in ("p256", "ECDSA"), ("rsa2048", "RSA"):
            tests[f"openssl 1.2 {group} {name} {kind}"] = with_openssl(
                ["-tls1_2", "-groups", group, "-cipher", f"ECDHE-{kind}-{suite}"], succeeds("TLS 1.2", name, f" {group},"), key)
# The server takes our first choice, which depends on the processor.
if platform.system() == "Darwin":
    has_aes = platform.machine() == "arm64" or b" AES " in subprocess.run(["sysctl", "-n", "machdep.cpu.features"], stdout=subprocess.PIPE).stdout + b" "
else:
    has_aes = " aes " in pathlib.Path("/proc/cpuinfo").read_text().replace("\n", " ")
for version in "-tls1_3", "-tls1_2":
    tests[f"openssl {version} first choice"] = with_openssl([version], succeeds(
        "AES-128-GCM" if has_aes else "ChaCha20-Poly1305", "X25519MLKEM768," if version == "-tls1_3" and has_mlkem else "X25519,"))
for version in "-tls1_3", "-tls1_2":
    for key in "p256", "p384", "rsa2048", "rsa4096":
        tests[f"openssl {version} {key}"] = with_openssl([version], succeeds(), key)
    for algorithm in "RSA-PSS+SHA256", "RSA-PSS+SHA384", "RSA-PSS+SHA512", "RSA+SHA256", "RSA+SHA384", "RSA+SHA512":
        if version == "-tls1_2" or "PSS" in algorithm:
            tests[f"openssl {version} {algorithm}"] = with_openssl([version, "-sigalgs", algorithm], succeeds(), "rsa2048")
    tests[f"openssl {version} asks for a certificate"] = with_openssl([version, "-verify", "1"], succeeds())
    tests[f"openssl {version} demands a certificate"] = with_openssl([version, "-Verify", "1"], fails("error: the server"))
    tests[f"openssl {version} small records"] = with_openssl([version, "-split_send_frag", "512", "-max_send_frag", "512"], succeeds())
    tests[f"openssl {version} protocol"] = with_openssl([version, "-alpn", "h2,http/1.1"], succeeds("'http/1.1'"))
    tests[f"openssl {version} other protocol"] = with_openssl([version, "-alpn", "h2"], fails("no common protocol"))
    tests[f"openssl {version} padding"] = with_openssl([version, "-record_padding", "100"], succeeds())
    tests[f"openssl {version} address"] = with_openssl([version], succeeds(), "address", host="127.0.0.1")
    tests[f"openssl {version} last point"] = with_openssl([version], succeeds(), host=HOST + ".")
    for key, text in {"wrong-host": "for another name", "old": "has expired", "for-clients": "not for servers",
                      "unknown": "not signed by a known authority", "address": "for another name"}.items():
        if key != "old" or has_old:
            tests[f"openssl {version} {key}"] = with_openssl([version], fails(text), key)
    tests[f"openssl {version} other host"] = with_openssl([version], fails("for another name"), host="other.example")
tests["openssl no common cipher"] = with_openssl(["-tls1_2", "-cipher", "ECDHE-ECDSA-AES128-SHA"], fails("nothing that both sides support"))
tests["openssl no exchange"] = with_openssl(["-tls1_2", "-cipher", "AES128-GCM-SHA256"], fails("nothing that both sides support"), "rsa2048")
if b"-no_ems" in subprocess.run(["openssl", "s_server", "-help"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout:
    # OpenSSL 3.0 cannot do it. The other server has the same test, "not extended".
    tests["openssl no extended secret"] = with_openssl(["-tls1_2", "-no_ems"], succeeds())

# The other server

p = 2**255 - 19


def x25519(k, u):
    k = int.from_bytes(bytes([k[0] & 248]) + k[1:31] + bytes([k[31] & 127 | 64]), "little")
    x1 = (int.from_bytes(u, "little") & (1 << 255) - 1) % p
    a, b, c, d = 1, 0, x1, 1
    for bit in range(254, -1, -1):
        if k >> bit & 1:
            a, b, c, d = c, d, a, b
        s, t = (a + b)**2 % p, (a - b)**2 % p
        e, da, cb = s - t, (c - d) * (a + b), (c + d) * (a - b)
        a, b, c, d = s * t % p, e * (s + 121665 * e) % p, (da + cb)**2 % p, x1 * (da - cb)**2 % p
        if k >> bit & 1:
            a, b, c, d = c, d, a, b
    return (a * pow(b, -1, p) % p).to_bytes(32, "little")


def chacha20(key, nonce, counter, data):
    words = lambda b: [int.from_bytes(b[i:i + 4], "little") for i in range(0, len(b), 4)]
    result = bytearray()
    for at in range(0, len(data), 64):
        start = words(b"expand 32-byte k") + words(key) + [counter + at // 64] + words(nonce)
        s = start[:]
        for i in range(80):
            k, diagonal = i % 4, i // 4 % 2
            x = (k, 4 + (k + diagonal) % 4, 8 + (k + 2 * diagonal) % 4, 12 + (k + 3 * diagonal) % 4)
            for a, b, c, bits in (0, 1, 3, 16), (2, 3, 1, 12), (0, 1, 3, 8), (2, 3, 1, 7):
                s[x[a]] = s[x[a]] + s[x[b]] & 0xFFFFFFFF
                v = s[x[c]] ^ s[x[a]]
                s[x[c]] = (v << bits | v >> 32 - bits) & 0xFFFFFFFF
        stream = b"".join((a + b & 0xFFFFFFFF).to_bytes(4, "little") for a, b in zip(s, start))
        result += bytes(a ^ b for a, b in zip(data[at:at + 64], stream))
    return bytes(result)


def tag(key, nonce, extra, packed):
    one_time = chacha20(key, nonce, 0, bytes(32))
    pad = lambda b: b + bytes(-len(b) % 16)
    blocks = pad(extra) + pad(packed) + len(extra).to_bytes(8, "little") + len(packed).to_bytes(8, "little")
    r, total = int.from_bytes(one_time[:16], "little") & 0x0FFFFFFC0FFFFFFC0FFFFFFC0FFFFFFF, 0
    for at in range(0, len(blocks), 16):
        total = (total + int.from_bytes(blocks[at:at + 16] + b"\1", "little")) * r % (2**130 - 5)
    return ((total + int.from_bytes(one_time[16:], "little")) % 2**128).to_bytes(16, "little")


n16 = lambda n: n.to_bytes(2, "big")
block = lambda size, *parts: len(b"".join(parts)).to_bytes(size, "big") + b"".join(parts)
message = lambda type, *parts: bytes([type]) + block(3, *parts)
sha = lambda data: hashlib.sha256(data).digest()
mac = lambda key, data: hmac.new(key, data, hashlib.sha256).digest()


def expand_label(secret, label, context=b"", size=32):
    info = n16(size) + block(1, b"tls13 " + label) + block(1, context)
    return mac(secret, info + b"\1")[:size]


def prf(secret, label, seed, size):
    seed, a, result = label + seed, label + seed, b""
    while len(result) < size:
        a = mac(secret, a)
        result += mac(secret, a + seed)
    return result[:size]


class Direction:
    def __init__(self, key=None, iv=None, is_13=True, secret=None):
        if secret:
            key, iv = expand_label(secret, b"key"), expand_label(secret, b"iv", size=12)
        self.key, self.iv, self.is_13, self.secret, self.sequence = key, iv, is_13, secret, 0

    def following(self):
        return Direction(secret=expand_label(self.secret, b"traffic upd"))

    def crypt(self, type, data, is_sealing):
        number = self.sequence.to_bytes(8, "big")
        nonce = self.iv[:4] + bytes(a ^ b for a, b in zip(self.iv[4:], number))
        self.sequence += 1
        size = len(data) if is_sealing else len(data) - 16
        extra = bytes([23, 3, 3]) + n16(size + 16) if self.is_13 else number + bytes([type, 3, 3]) + n16(size)
        if is_sealing:
            packed = chacha20(self.key, nonce, 1, data)
            return packed + tag(self.key, nonce, extra, packed)
        assert tag(self.key, nonce, extra, data[:-16]) == data[-16:], "the client has encrypted it in a wrong way"
        return chacha20(self.key, nonce, 1, data[:-16])


class Server:
    """Talks to one client. `change(name, value)` can replace everything that is sent."""

    def __init__(self, connection, change):
        self.connection, self.change = connection, change
        self.reading = self.writing = None
        self.transcript = b""
        self.input = b""
        self.messages = b""

    # Records

    def send_raw(self, data):
        self.connection.sendall(data)

    def record(self, type, data, padding=0):
        outer = type
        if self.writing:
            if self.writing.is_13:
                data, outer = data + bytes([type]) + bytes(padding), 23
            data = self.writing.crypt(type, data, True)
        self.send_raw(bytes([outer, 3, 3]) + n16(len(data)) + data)

    def receive(self):
        while len(self.input) < 5 or len(self.input) < 5 + int.from_bytes(self.input[3:5], "big"):
            try:
                data = self.connection.recv(65536)
            except TimeoutError:  # the client waits too, because a size was changed
                self.connection.shutdown(socket.SHUT_WR)
                self.connection.settimeout(20)
                continue
            if not data:
                raise EOFError
            self.input += data
        type, size = self.input[0], int.from_bytes(self.input[3:5], "big")
        data, self.input = self.input[5:5 + size], self.input[5 + size:]
        # An alert is not encrypted if the client has not seen our key yet.
        is_plain = type == 20 or type == 21 and size == 2
        if self.reading and not (is_plain and self.reading.is_13):
            data = self.reading.crypt(type, data, False)
            if self.reading.is_13:
                data = data.rstrip(b"\0")
                type, data = data[-1], data[:-1]
        if type == 21 and data[1] not in (0, 100):
            raise EOFError
        return type, data

    def receive_message(self, type):
        while len(self.messages) < 4:
            kind, data = self.receive()
            if kind == 20 and self.version == 13:
                continue
            assert kind == 22, f"record {kind} instead of a message"
            self.messages += data
        size = 4 + int.from_bytes(self.messages[1:4], "big")
        result, self.messages = self.messages[:size], self.messages[size:]
        assert result[0] == type and len(result) == size, f"message {result[0]} instead of {type}"
        self.transcript += result
        return result[4:]

    def send(self, name, data):
        """Sends a message. The transcript always has the right one."""
        self.transcript += data
        self.before(name)
        changed = self.change(name, data)
        if changed is None:
            return
        size = self.change("record size", 16000)
        for at in range(0, len(changed), size):
            self.record(22, changed[at:at + size], self.change("padding", 0))

    def before(self, name):
        action = self.change("before " + name, None)
        if action:
            action(self)

    # The handshake

    def hello(self):
        self.version = 13
        hello = self.receive_message(1)
        self.client_random = hello[2:34]
        size = hello[34]
        self.session = hello[35:35 + size]
        at = 35 + size
        at += 2 + int.from_bytes(hello[at:at + 2], "big")
        at += 1 + hello[at]
        extensions, self.extensions = hello[at + 2:], {}
        while extensions:
            size = int.from_bytes(extensions[2:4], "big")
            self.extensions[int.from_bytes(extensions[:2], "big")] = extensions[4:4 + size]
            extensions = extensions[4 + size:]
        name = self.extensions.get(0)
        if self.change("for an address", False):
            assert name is None, name
        else:
            assert name[5:] == HOST.encode(), name

    def server_hello(self, name, random, suite, extensions):
        change = lambda part, value: self.change(f"{name} {part}", value)
        self.random = random = change("random", random)
        extensions = change("extensions", extensions)
        return message(2, n16(change("version", 0x0303)), random, block(1, change("session", self.session)),
                       n16(change("suite", suite)), bytes([change("compression", 0)]),
                       block(2, *(n16(type) + block(2, data) for type, data in extensions)))

    def sign(self, content):
        key = self.change("key", "p256")
        return openssl("dgst", "-sha256", "-sign", f"{key}.key", data=content)

    def certificates(self):
        return self.change("certificates", [leaf_der["p256"], middle_der])

    def run_13(self):
        self.hello()
        if self.change("with retry", False):
            hello = self.transcript
            self.transcript = message(254, sha(hello))
            self.send("retry", self.server_hello("retry", sha(b"HelloRetryRequest"), 0x1303,
                                                 [(43, n16(0x0304)), (44, block(2, b"a cookie"))]))
            self.hello()
            assert self.extensions[44] == block(2, b"a cookie")
        share = self.extensions[51]
        assert share[2:6] == n16(4588) + n16(1216) and share[1222:1226] == n16(29) + n16(32) and len(share) == 1258
        secret = os.urandom(32)
        own = self.change("share", x25519(secret, (9).to_bytes(32, "little")))
        self.send("hello", self.server_hello("hello", os.urandom(32), 0x1303, [(43, n16(0x0304)), (51, n16(29) + block(2, own))]))
        zeros, nothing = bytes(32), sha(b"")
        derive = lambda key, label: expand_label(key, label, sha(self.transcript))
        handshake = mac(expand_label(mac(zeros, zeros), b"derived", nothing), x25519(secret, share[1226:]))
        client, server = derive(handshake, b"c hs traffic"), derive(handshake, b"s hs traffic")
        if self.change("encryption", True):
            self.writing = Direction(secret=server)
        self.send("extensions", message(8, block(2, *(n16(t) + block(2, d) for t, d in self.change("other extensions", [])))))
        if self.change("with request", False):
            self.send("request", message(13, block(1), block(2, n16(13) + block(2, block(2, n16(0x0403))))))
        entry = lambda data: block(3, data) + block(2, self.change("entry extensions", b""))
        self.send("certificate", message(11, block(1, self.change("context", b"")), block(3, *map(entry, self.certificates()))))
        content = b" " * 64 + b"TLS 1.3, server CertificateVerify\0" + sha(self.transcript)
        signature = self.sign(self.change("signed", content))
        self.send("verify", message(15, n16(self.change("scheme", 0x0403)), block(2, signature)))
        finished = mac(expand_label(server, b"finished"), sha(self.transcript))
        self.send("finished", message(20, self.change("finished data", finished)))
        main = mac(expand_label(handshake, b"derived", nothing), zeros)
        client_main, server_main = derive(main, b"c ap traffic"), derive(main, b"s ap traffic")
        self.reading = Direction(secret=client)
        if self.change("with request", False):
            assert self.receive_message(11) == b"\0\0\0\0"
        expected = mac(expand_label(client, b"finished"), sha(self.transcript))
        assert self.receive_message(20) == expected, "the client has a wrong 'finished'"
        self.reading, self.writing = Direction(secret=client_main), Direction(secret=server_main)

    def run_12(self):
        self.hello()
        self.version = 12
        extensions = [(0xFF01, b"\0")]
        is_extended = self.change("is extended", True)
        if is_extended:
            extensions.append((23, b""))
        self.send("hello", self.server_hello("hello", os.urandom(32), 0xCCA9, extensions))
        self.send("certificate", message(11, block(3, *(block(3, c) for c in self.certificates()))))
        secret = os.urandom(32)
        own = self.change("share", x25519(secret, (9).to_bytes(32, "little")))
        params = self.change("params", b"\3" + n16(29) + block(1, own))
        signature = self.sign(self.change("signed", self.client_random + self.random + params))
        self.send("exchange", message(12, params, n16(self.change("scheme", 0x0403)), block(2, signature)))
        if self.change("with request", False):
            self.send("request", message(13, block(1, b"\x40"), block(2, n16(0x0403)), block(2)))
        self.send("done", message(14))
        if self.change("with request", False):
            assert self.receive_message(11) == b"\0\0\0"
        share = self.receive_message(16)
        shared = x25519(secret, share[1:])
        randoms = self.client_random + self.random
        main = prf(shared, b"extended master secret", sha(self.transcript), 48) if is_extended else \
            prf(shared, b"master secret", randoms, 48)
        keys = prf(main, b"key expansion", self.random + self.client_random, 88)
        type, data = self.receive()
        assert type == 20 and data == b"\1" and not self.messages
        self.reading = Direction(keys[:32], keys[64:76], False)
        expected = prf(main, b"client finished", sha(self.transcript), 12)
        assert self.receive_message(20) == expected, "the client has a wrong 'finished'"
        finished = prf(main, b"server finished", sha(self.transcript), 12)
        self.before("change")
        if self.change("change", True):
            self.record(20, b"\1")
        self.writing = Direction(keys[32:64], keys[76:88], False)
        self.send("finished", message(20, self.change("finished data", finished)))

    def talk(self):
        """Answers each line, until the client has finished."""
        self.before("data")
        while True:
            type, data = self.receive()
            if type == 21 and data == b"\1\x64":  # no new handshake
                continue
            if type == 21:
                break
            if type == 22:
                assert data == message(24, b"\0"), data
                self.reading = self.reading.following()
                self.change("was updated", None)
                continue
            self.before("answer")
            self.record(23, b"answer to " + data)
        self.before("end")
        if self.change("end", True):
            self.record(21, b"\1\0")

    def update(self, question):
        self.record(22, message(24, bytes([question])))
        self.writing = self.writing.following()


def with_server(version, check, changes, is_strict=True):
    """Without `is_strict`, the server may have problems too, and not every change must be used."""
    calls = {}

    def change(name, value):
        if name not in changes:
            return value
        calls[name] = calls.get(name, 0) + 1
        new = changes[name]
        return new(value) if callable(new) and not name.startswith("before ") else new

    def test():
        listener = socket.create_server(("127.0.0.1", 0))
        problems = []

        def serve():
            connection = listener.accept()[0]
            connection.settimeout(3)
            with connection:
                server = Server(connection, change)
                try:
                    server.run_13() if version == 13 else server.run_12()
                    server.talk()
                except (EOFError, ConnectionError):
                    pass
                except Exception as problem:
                    problems.append(f"server: {type(problem).__name__} {problem}")

        thread = threading.Thread(target=serve, daemon=True)
        thread.start()
        try:
            host = "127.0.0.1" if "for an address" in changes else HOST
            result = check(run_client(listener.getsockname()[1], b"line\n" * 3, host, ["lines"]))
            thread.join(20)
        finally:
            listener.close()
        if not is_strict:
            return result
        unused = [name for name in changes if name not in calls]
        return result or "; ".join(problems) or (f"never used: {unused}" if unused else None)
    return test


def answers(result):
    text = result.stderr.decode()
    if result.returncode or result.stdout != b"answer to line\n" * 3:
        return f"status {result.returncode}, {result.stdout}, {text}"


def part(result):  # fails after some answers
    text = result.stderr.decode()
    return None if result.returncode == 1 and "error: " in text and b"evil" not in result.stdout else \
        f"status {result.returncode}, {result.stdout}, {text}"


def was_cut(result):
    text = result.stderr.decode()
    return None if result.returncode == 1 and "error: the server has cut the connection" in text else \
        f"status {result.returncode}, {result.stdout}, {text}"


def update_inside(server):
    """The key changes in the middle of a message."""
    ticket = message(4, bytes(20))
    server.record(22, message(24, b"\0") + ticket[:5])
    server.writing = server.writing.following()
    server.record(22, ticket[5:])


flip = lambda at, bit=1: lambda data: data[:at % len(data)] + bytes([data[at % len(data)] ^ bit]) + data[at % len(data) + 1:]
raw = lambda type, data: lambda server: server.send_raw(bytes([type, 3, 3]) + n16(len(data)) + data)
send = lambda type, data: lambda server: server.record(type, data)
many = lambda count, action: lambda server: [action(server) for _ in range(count)] and None
add = lambda *extensions: lambda old: old + list(extensions)
cut = lambda server: server.connection.shutdown(socket.SHUT_RDWR)

unexpected, changed = "unexpected", "somebody has changed"
address = {"for an address": True, "key": "address", "certificates": [leaf_der["address"], middle_der]}
both = {
    "normal": (answers, {}),
    "tiny records": (answers, {"record size": 1}),
    "request": (answers, {"with request": True}),
    "warnings": (answers, {"before answer": send(23, b"")}),
    "empty data": (fails("without meaning"), {"before answer": many(40, send(23, b""))}),
    "legacy version 1.3": (fails("neither TLS 1.2 nor 1.3"), {"hello version": 0x0304}),
    "legacy version 1.1": (fails("neither TLS 1.2 nor 1.3"), {"hello version": 0x0302}),
    "unknown cipher": (fails("cipher that was not offered"), {"hello suite": 0x1304}),
    "old cipher": (fails("cipher that was not offered"), {"hello suite": 0x002F}),
    "compression": (fails("compression"), {"hello compression": 1}),
    "unknown extension": (fails("was not asked"), {"hello extensions": add((0x1234, b""))}),
    "extension twice": (fails("twice"), {"hello extensions": lambda old: old + old[:1]}),
    "zero share": (fails("wrong key"), {"share": bytes(32)}),
    "one share": (fails("wrong key"), {"share": b"\1" + bytes(31)}),
    "short share": (fails("wrong key"), {"share": bytes([9] * 31)}),
    "no hello": (fails(unexpected), {"hello": None}),
    "no certificate": (fails("the server sends"), {"certificate": None}),
    "empty certificates": (fails("wrong form"), {"certificates": []}),
    "no middle": (fails("known authority"), {"certificates": [leaf_der["p256"]]}),
    "wrong order": (fails("certificate is"), {"certificates": [middle_der, leaf_der["p256"]]}),
    "extra certificates": (answers, {"certificates": lambda old: old + [b"junk", leaf_der["unknown"]]}),
    "junk first": (fails("not valid"), {"certificates": lambda old: [b"junk"] + old}),
    "too many certificates": (fails("too complex"), {"certificates": lambda old: old * 9}),
    "stolen certificate": (fails("does not have the key"), {"key": "unknown"}),
    "signature of something else": (fails("does not have the key"), {"signed": b"something else"}),
    "wrong scheme": (fails("the server"), {"scheme": 0x0804}),
    "unknown scheme": (fails("way that was not offered"), {"scheme": 0x0203}),
    "wrong finished": (fails("changed the handshake"), {"finished data": flip(3)}),
    "short finished": (fails("changed the handshake"), {"finished data": lambda old: old[:-1]}),
    "empty finished": (fails("changed the handshake"), {"finished data": b""}),
    "data instead of finished": (fails(""), {"before finished": send(23, b"evil")}),
    "data too early": (fails("the server sends something unexpected"), {"before hello": raw(23, b"evil")}),
    "not TLS": (fails("does not speak TLS"), {"before hello": lambda s: s.send_raw(b"HTTP/1.1 400 Bad Request\r\n\r\n")}),
    "empty message record": (fails("empty record"), {"before hello": raw(22, b"")}),
    "long record": (fails("too long"), {"before hello": raw(22, bytes(16385))}),
    "long message": (fails("too long"), {"before hello": raw(22, b"\2\xff\xff\xff")}),
    "long alert": (fails("wrong size"), {"before hello": raw(21, b"\2\x28\0")}),
    "refused": (fails("nothing that both sides support"), {"before hello": raw(21, b"\2\x28")}),
    "ended": (fails("has ended the connection"), {"before hello": raw(21, b"\1\0")}),
    "many warnings": (fails("without meaning"), {"before hello": many(40, raw(21, b"\1\x70"))}),
    "one warning": (answers, {"before hello": raw(21, b"\1\x70")}),
    "cut": (was_cut, {"end": False, "before end": cut}),
    "cut without the end": (was_cut, {"end": False}),
    "changed data": (part, {"before answer": raw(23, os.urandom(50))}),
    "short data": (part, {"before answer": raw(23, b"evil")}),
    "plain data": (part, {"before answer": raw(23, b"evil" * 10)}),
    "plain alert": (part, {"before end": raw(21, b"\1\0")}),
    "unknown record": (part, {"before answer": raw(24, b"evil")}),
    "finished again": (part, {"before answer": send(22, message(20, bytes(32)))}),
    "address": (answers, address),
    "change after the handshake": (part, {"before answer": raw(20, b"\1")}),
}
for name, (check, changes) in both.items():
    for version in 13, 12:
        tests[f"rules 1.{version - 10} {name}"] = with_server(version, check, changes)
only_13 = {
    "padding": (answers, {"padding": 300}),
    "retry": (answers, {"with retry": True}),
    "retry twice": (fails("twice"), {"with retry": True, "before hello": lambda s: s.record(22, s.server_hello("x", sha(b"HelloRetryRequest"), 0x1303, [(43, n16(0x0304)), (44, block(2, b"x"))]))}),
    "retry without a change": (fails("without a change"), {"with retry": True, "retry extensions": [(43, n16(0x0304))]}),
    "retry with the same group": (fails("wrong group"), {"with retry": True, "retry extensions": [(43, n16(0x0304)), (51, n16(29))]}),
    "retry with the other group": (fails("wrong group"), {"with retry": True, "retry extensions": [(43, n16(0x0304)), (51, n16(4588))]}),
    "retry with an unknown group": (fails("wrong group"), {"with retry": True, "retry extensions": [(43, n16(0x0304)), (51, n16(30))]}),
    "retry with an empty cookie": (fails("wrong cookie"), {"with retry": True, "retry extensions": [(43, n16(0x0304)), (44, block(2))]}),
    "retry with TLS 1.2": (fails("changed the version"), {"with retry": True, "retry extensions": [], "retry suite": 0xCCA9}),
    "another cipher after a retry": (fails("changed the cipher"), {"with retry": True, "hello suite": 0x1301}),
    "TLS 1.2 after a retry": (fails("changed the version"), {"with retry": True, "hello extensions": [], "hello suite": 0xCCA9}),
    "cookie in hello": (fails("wrong cookie"), {"hello extensions": add((44, block(2, b"x")))}),
    "other version": (fails("version that was not offered"), {"hello extensions": lambda old: [(43, n16(0x0303)), old[1]]}),
    "version 1.4": (fails("version that was not offered"), {"hello extensions": lambda old: [(43, n16(0x0305)), old[1]]}),
    "cipher of 1.2": (fails("cipher that was not offered"), {"hello suite": 0xCCA9}),
    "no share": (fails("no key"), {"hello extensions": lambda old: old[:1]}),
    "other group": (fails("another group"), {"hello extensions": lambda old: [old[0], (51, n16(23) + block(2, bytes(65)))]}),
    "mlkem: another secret": (fails(changed), {"hello extensions": lambda old: [old[0], (51, n16(4588) + block(2, bytes(1088), b"\x09" * 32))]}),
    "mlkem: short": (fails("wrong key"), {"hello extensions": lambda old: [old[0], (51, n16(4588) + block(2, bytes(1087), b"\x09" * 32))]}),
    "mlkem: a key and no answer": (fails("wrong key"), {"hello extensions": lambda old: [old[0], (51, n16(4588) + block(2, b"\x09" * 1216))]}),
    "mlkem: zero share": (fails("wrong key"), {"hello extensions": lambda old: [old[0], (51, n16(4588) + block(2, os.urandom(1088), bytes(32)))]}),
    "other session": (fails("another message"), {"hello session": bytes(32)}),
    "no session": (fails("another message"), {"hello session": b""}),
    "extension of 1.2": (fails("mixes"), {"hello extensions": add((23, b""))}),
    "no encryption": (fails(changed), {"encryption": False}),
    "message across the key": (fails("where the key changes"), {"hello": lambda data: data + b"\x08\0\0\2\0\0"}),
    "part across the key": (fails("where the key changes"), {"hello": lambda data: data + b"\x08"}),
    "after finished": (fails("where the key changes"), {"finished": lambda data: data + b"\4"}),
    "share in the second list": (fails("was not asked"), {"other extensions": [(51, b"")]}),
    "early data": (fails("was not asked"), {"other extensions": [(42, b"")]}),
    "name": (answers, {"other extensions": [(0, b""), (10, block(2, n16(29)))]}),
    "name twice": (fails("twice"), {"other extensions": [(0, b""), (0, b"")]}),
    "name with data": (fails("wrong form"), {"other extensions": [(0, b"x")]}),
    "name for an address": (fails("was not asked"), {**address, "other extensions": [(0, b"")]}),
    "protocol": (answers, {"other extensions": [(16, block(2, block(1, b"http/1.1")))]}),
    "protocol not offered": (fails("protocol that was not offered"), {"other extensions": [(16, block(2, block(1, b"h2")))]}),
    "two protocols": (fails("wrong form"), {"other extensions": [(16, block(2, block(1, b"http/1.1") * 2))]}),
    "context": (fails("wrong form"), {"context": b"x"}),
    "entry extensions": (fails("was not asked"), {"entry extensions": n16(5) + block(2, b"")}),
    "no extensions": (fails(unexpected), {"extensions": None}),
    "no verify": (fails(unexpected), {"verify": None}),
    "no finished": (fails(""), {"finished": None, "before finished": cut}),
    "old signature": (fails("way that was not offered"), {"scheme": 0x0401, "key": "rsa2048", "certificates": [leaf_der["rsa2048"], middle_der]}),
    "scheme of another curve": (fails("way that was not offered"), {"scheme": 0x0503}),
    "signature of a client": (fails("does not have the key"), {"signed": lambda data: data.replace(b"server", b"client")}),
    "change records": (answers, {"before hello": raw(20, b"\1"), "before extensions": raw(20, b"\1"), "before finished": raw(20, b"\1")}),
    "wrong change": (fails("change cipher spec"), {"before extensions": raw(20, b"\2")}),
    "long change": (fails("change cipher spec"), {"before extensions": raw(20, b"\1\1")}),
    "many changes": (fails("without meaning"), {"before extensions": many(40, raw(20, b"\1"))}),
    "plain message": (fails(changed), {"before extensions": raw(22, b"\x08\0\0\2\0\0")}),
    "only padding": (fails(changed), {"before extensions": lambda s: s.send_raw(b"\x17\3\3" + n16(26) + s.writing.crypt(0, bytes(10), True))}),
    "tickets": (answers, {"before data": send(22, message(4, bytes(8), block(1, b"n"), block(2, b"ticket"), block(2)) * 2)}),
    "many tickets": (part, {"before data": many(40, send(22, message(4, b"x")))}),
    "update": (answers, {"before answer": lambda s: s.update(0)}),
    "update both": (answers, {"before answer": lambda s: s.update(1), "was updated": None}),
    "many updates": (part, {"before answer": many(40, lambda s: s.update(0))}),
    "update inside a message": (part, {"before answer": update_inside}),
    "wrong update": (part, {"before answer": send(22, message(24, b"\2"))}),
    "update without a new key": (part, {"before answer": send(22, message(24, b"\0"))}),
    "data inside a message": (part, {"before answer": send(22, b"\4\0")}),
    "late request": (part, {"before answer": send(22, message(13, block(1, b"x"), block(2)))}),
    "user canceled": (answers, {"before answer": send(21, b"\1\x5a")}),
    "late alert": (part, {"before answer": send(21, b"\1\x28")}),
}
for name, (check, changes) in only_13.items():
    tests[f"rules 1.3 {name}"] = with_server(13, check, changes)
only_12 = {
    "not extended": (answers, {"is extended": False}),
    "downgrade from 1.3": (fails("older version"), {"hello random": lambda r: r[:24] + b"DOWNGRD\1"}),
    "downgrade from 1.2": (fails("older version"), {"hello random": lambda r: r[:24] + b"DOWNGRD\0"}),
    "no downgrade": (answers, {"hello random": lambda r: r[:24] + b"DOWNGRD\2"}),
    "cipher of 1.3": (fails("cipher that was not offered"), {"hello suite": 0x1303}),
    "share of 1.3": (fails("mixes"), {"hello extensions": add((51, b""))}),
    "cipher for RSA": (fails("does not fit the cipher"), {"hello suite": 0xCCA8}),
    "renegotiation": (fails("does not exist"), {"hello extensions": [(0xFF01, b"\1x")]}),
    "no extensions": (answers, {"is extended": False, "hello extensions": []}),
    "useless extension": (answers, {"hello extensions": add((10, b"\0\2\0\x1d"), (11, b"\1\0"), (0, b""))}),
    "name with data": (fails("wrong form"), {"hello extensions": add((0, b"x"))}),
    "name for an address": (fails("was not asked"), {**address, "hello extensions": add((0, b""))}),
    "other group": (fails("group that was not offered"), {"params": lambda old: b"\3" + n16(30) + old[3:]}),
    "group of 1.3": (fails("group that was not offered"), {"params": lambda old: b"\3" + n16(4588) + old[3:]}),
    "explicit curve": (fails("group that was not offered"), {"params": lambda old: b"\1" + old[1:]}),
    "no exchange": (fails(unexpected), {"exchange": None}),
    "no done": (fails(unexpected), {"done": None, "before done": raw(20, b"\1")}),
    "early change": (fails(unexpected), {"before certificate": raw(20, b"\1")}),  # CVE-2014-0224
    "change before done": (fails(unexpected), {"before done": raw(20, b"\1")}),
    "no change": (fails("does not use the key"), {"change": False}),
    "message before the change": (fails("does not use the key"), {"before change": raw(22, b"\x14\0")}),
    "nonempty done": (fails("wrong form"), {"done": message(14, b"x")}),
    "ticket": (fails("does not use the key"), {"before change": raw(22, message(4, bytes(4), block(2)))}),
    "signature of other randoms": (fails("does not have the key"), {"signed": lambda data: bytes(32) + data[32:]}),
    "hello request": (answers, {"before answer": send(22, message(0))}),
    "many hello requests": (part, {"before answer": many(40, send(22, message(0)))}),
}
for name, (check, changes) in only_12.items():
    tests[f"rules 1.2 {name}"] = with_server(12, check, changes)

# Any change of any message must end in an error, and never in a crash.
for version, names in (13, ["hello", "extensions", "certificate", "verify", "finished"]), (12, ["hello", "certificate", "exchange", "done", "finished"]):
    for name in names:
        for i in range(12):
            at, bit = int.from_bytes(sha(f"{version} {name} {i}".encode())[:4], "big"), 1 << i % 8
            at = at if i > 5 else i  # the first bytes are the most interesting
            tests[f"changed 1.{version - 10} {name} {i}"] = with_server(version, fails(""), {name: flip(at, bit)}, False)
            if i < 6:
                short = lambda data, i=i: data[:i * len(data) // 6]
                tests[f"cut 1.{version - 10} {name} {i}"] = with_server(
                    version, fails(""), {name: lambda data, short=short: short(data) or None, "before " + {
                        "hello": "extensions" if version == 13 else "certificate", "extensions": "certificate", "certificate":
                        "verify" if version == 13 else "exchange", "verify": "finished", "exchange": "done", "done": "finished",
                        "finished": "data"}[name]: cut}, False)

wanted = sys.argv[1] if len(sys.argv) > 1 else ""
selected = {name: test for name, test in tests.items() if wanted in name}


def run(item):
    start = time.monotonic()
    try:
        return item[0], item[1]()
    except Exception as problem:
        return item[0], f"{type(problem).__name__}: {problem}"
    finally:
        if os.environ.get("TIMES"):
            print(f"{time.monotonic() - start:.2f} {item[0]}")


failed = 0
with concurrent.futures.ThreadPoolExecutor(8) as pool:
    for name, problem in pool.map(run, selected.items()):
        if problem:
            failed += 1
            print(f"FAILED {name}: {problem.strip()}")
os.chdir("/")
shutil.rmtree(directory)
print(f"{len(selected)} connections, {failed} failed")
sys.exit(failed > 0 or not selected)
