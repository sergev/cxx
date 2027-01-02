#!/usr/bin/env python3
# Tests the server of the package tls with other clients, and with one that breaks the rules.
#
#   packages/tls/tests/server_interop.py [filter]
#
# Needs OpenSSL 3.5 for everything. The server is examples/server.cpp, which sends everything back.
# CXX_TOOL selects the cxx program.
#
# The client that breaks the rules is in this file: TLS 1.3 with one cipher and one group. Each test
# changes something in what it sends, and tells which alert must come.
import concurrent.futures
import os
import re
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time

sys.dont_write_bytecode = True  # nothing is left in the package
from simple_tls import Direction, block, expand_label, mac, message, n16, sha, x25519

package = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
cxx = os.environ.get("CXX_TOOL", os.path.join(package, "../../tool/build/cxx"))
for name in "client", "server":
    built = subprocess.run([cxx, "run", "--release", "--example", name], cwd=package, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if built.returncode:
        sys.exit(built.stdout.decode())
client, server = (os.path.join(package, "build/example-release", name) for name in ("client", "server"))
directory = tempfile.mkdtemp()
os.chdir(directory)


def openssl(*arguments):
    return subprocess.run(["openssl", *arguments], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=True).stdout


def make(name, curve, issuer, extensions):
    openssl("genpkey", "-algorithm", "EC", "-pkeyopt", f"ec_paramgen_curve:{curve}", "-out", f"{name}.key")
    openssl("req", "-new", "-key", f"{name}.key", "-subj", f"/CN={name}", "-out", f"{name}.csr")
    with open(f"{name}.ext", "w") as file:
        file.write(extensions + "\nsubjectKeyIdentifier=hash\nauthorityKeyIdentifier=keyid\n")
    signer = ["-key", f"{name}.key"] if issuer == name else ["-CA", f"{issuer}.pem", "-CAkey", f"{issuer}.key"]
    openssl("x509", "-req", "-in", f"{name}.csr", *signer, "-extfile", f"{name}.ext", "-days", "30", "-out", f"{name}.pem")


make("root", "P-256", "root", "basicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign")
make("middle", "P-256", "root", "basicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign")
make("first", "P-256", "middle", "subjectAltName=DNS:first.example,IP:127.0.0.1")
make("second", "P-384", "middle", "subjectAltName=DNS:second.example")
for name in "first", "second":
    with open(f"{name}-chain.pem", "w") as chain:
        for part in name, "middle":
            with open(f"{part}.pem") as file:
                chain.write(file.read())
tests = {}


class Running:
    """A server for one test. `log` has what it says about its connections."""

    def __enter__(self):
        self.process = subprocess.Popen([server, "127.0.0.1:0", "first-chain.pem", "first.key", "second-chain.pem", "second.key"],
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.port = int(self.process.stdout.readline().rsplit(":", 1)[1])
        self.lines = []
        self.reader = threading.Thread(target=lambda: self.lines.extend(iter(self.process.stderr.readline, "")))
        self.reader.start()
        return self

    def log(self, part):
        """Waits until this was said."""
        end = time.monotonic() + 15
        while time.monotonic() < end:
            if any(part in line for line in self.lines):
                return
            time.sleep(0.01)
        raise AssertionError(f"no '{part}' in {self.lines}")

    def __exit__(self, *_):
        is_running = self.process.poll() is None
        self.process.kill()
        self.process.wait()
        self.reader.join()
        self.process.stdout.close()
        self.process.stderr.close()
        assert is_running, f"the server has crashed: {self.lines}"


# OpenSSL


def with_openssl(options, *parts, fails=None, name="first.example", certificate=None):
    def test():
        with Running() as running:
            process = subprocess.Popen(["openssl", "s_client", "-connect", f"127.0.0.1:{running.port}", "-CAfile", "root.pem", "-servername", name,
                                        "-verify_return_error", "-quiet", *options], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            try:
                if fails:
                    process.wait(20)
                    said = process.stderr.read().decode()
                    assert fails in said, said
                else:
                    process.stdin.write(b"hello\n")
                    process.stdin.flush()
                    answer = process.stdout.readline()
                    assert answer == b"hello\n", process.stderr.read() if not answer else answer
                for part in parts:
                    running.log(part)
            finally:
                process.kill()
                process.wait()
                for file in process.stdin, process.stdout, process.stderr:
                    file.close()
    return test


suites = {"TLS_CHACHA20_POLY1305_SHA256": "ChaCha20-Poly1305", "TLS_AES_128_GCM_SHA256": "AES-128-GCM", "TLS_AES_256_GCM_SHA384": "AES-256-GCM"}
has_mlkem = b"X25519MLKEM768" in openssl("list", "-kem-algorithms")
if not has_mlkem:
    print("X25519MLKEM768 is not tested with OpenSSL, which needs version 3.5 for it")
for group in (["X25519MLKEM768"] if has_mlkem else []) + ["X25519", "P-256", "P-384"]:
    for suite, cipher in suites.items():
        tests[f"openssl {group} {cipher}"] = with_openssl(["-groups", group, "-ciphersuites", suite], f"TLS 1.3, {cipher}, {group}, ''")
    tests[f"openssl again for {group}"] = with_openssl(["-groups", f"P-521:{group}"], f", {group},")
    tests[f"openssl again for {group}, other hash"] = with_openssl(
        ["-groups", f"P-521:{group}", "-ciphersuites", "TLS_AES_256_GCM_SHA384"], f"AES-256-GCM, {group},")
tests["openssl second name"] = with_openssl(["-verify_hostname", "second.example"], name="second.example")
tests["openssl unknown name"] = with_openssl(["-verify_hostname", "first.example"], name="third.example")
tests["openssl only P-384"] = with_openssl(["-sigalgs", "ecdsa_secp384r1_sha384:rsa_pss_rsae_sha256", "-verify_hostname", "second.example"])
tests["openssl only RSA"] = with_openssl(["-sigalgs", "rsa_pss_rsae_sha256"], "cannot check our kind of certificate", fails="handshake failure")
tests["openssl protocol"] = with_openssl(["-alpn", "h2,echo,http/1.1"], "'http/1.1'")
tests["openssl second protocol"] = with_openssl(["-alpn", "h2,echo"], "'echo'")
tests["openssl no protocol"] = with_openssl(["-alpn", "h2"], "no common protocol", fails="SSL alert number 120")  # OpenSSL 3.0 has no words for it
tests["openssl 1.2"] = with_openssl(["-tls1_2"], "does not have TLS 1.3", fails="protocol version")
tests["openssl no common group"] = with_openssl(["-groups", "P-521"], "no common group", fails="handshake failure")
tests["openssl unknown root"] = with_openssl(["-CAfile", "first.pem"], "does not know who has signed", fails="verify failed")
tests["openssl small records"] = with_openssl(["-max_send_frag", "512"])
tests["openssl plain look"] = with_openssl(["-no_middlebox"])


# Python, and our own client


def python(name="first.example", count=20):
    def test():
        context = ssl.create_default_context(cafile="root.pem")
        with Running() as running:
            def talk(number):
                data = os.urandom(100_000 + number)
                with context.wrap_socket(socket.create_connection(("127.0.0.1", running.port), 20), server_hostname=name) as connection:
                    answer = b""
                    for at in range(0, len(data), 10000):
                        connection.sendall(data[at:at + 10000])
                        while len(answer) < min(at + 10000, len(data)):
                            answer += connection.recv(65536)
                    connection.unwrap()  # both announce the end
                assert answer == data
            with concurrent.futures.ThreadPoolExecutor(8) as pool:
                list(pool.map(talk, range(count)))
    return test


def own(host, data, *parts):
    def test():
        with Running() as running:
            result = subprocess.run([client, host, str(running.port), "127.0.0.1"], input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60,
                                    env={**os.environ, "SSL_CERT_FILE": "root.pem"})
            assert result.stdout == data and result.returncode == 0, result.stderr
            for part in parts:
                running.log(part)
    return test


tests["python"] = python()
tests["python second name"] = python("second.example", 3)
tests["own client"] = own("first.example", b"hello", "X25519MLKEM768, 'http/1.1'")
tests["own client, address"] = own("127.0.0.1", b"hello")
tests["own client, large"] = own("second.example", os.urandom(20_000))


# The client that breaks the rules


class Alert(Exception):
    pass


class Client:
    """Talks to the server. `change(name, value)` can replace everything that is sent."""

    def __init__(self, port, change):
        self.connection = socket.create_connection(("127.0.0.1", port), 15)
        self.change = change
        self.reading = self.writing = None
        self.transcript = self.input = self.messages = b""

    # Records

    def raw(self, data):
        try:
            self.connection.sendall(data)
        except (BrokenPipeError, ConnectionResetError):
            pass  # the server has ended the connection, and its alert is still to be read

    def record(self, type, data, padding=0):
        outer = type
        if self.writing:
            data, outer = self.writing.crypt(type, data + bytes([type]) + bytes(padding), True), 23
        self.raw(bytes([outer, 3, 3]) + n16(len(data)) + data)

    def receive(self):
        while len(self.input) < 5 or len(self.input) < 5 + int.from_bytes(self.input[3:5], "big"):
            data = self.connection.recv(65536)
            if not data:
                raise EOFError("the server has ended the connection")
            self.input += data
        type, size = self.input[0], int.from_bytes(self.input[3:5], "big")
        data, self.input = self.input[5:5 + size], self.input[5 + size:]
        if self.reading and type != 20:
            data = self.reading.crypt(type, data, False).rstrip(b"\0")
            type, data = data[-1], data[:-1]
        if type == 21 and data[1] != 0:
            assert data[0] == 2
            raise Alert(data[1])
        return type, data

    def receive_message(self, type):
        while len(self.messages) < 4 or len(self.messages) < 4 + int.from_bytes(self.messages[1:4], "big"):
            kind, data = self.receive()
            if kind == 20 and self.change("session", b"s" * 32):
                continue
            assert kind == 22, f"record {kind} instead of a message"
            self.messages += data
        size = 4 + int.from_bytes(self.messages[1:4], "big")
        result, self.messages = self.messages[:size], self.messages[size:]
        assert result[0] == type, f"message {result[0]} instead of {type}"
        self.transcript += result
        return result[4:]

    def before(self, name):
        action = self.change("before " + name, None)
        if action:
            action(self)

    def send(self, name, data):
        self.transcript += data
        self.before(name)
        data = self.change(name, data)
        size = self.change("record size", 16000)
        for at in range(0, len(data), size):
            self.record(22, data[at:at + size], self.change("padding", 0))

    # The handshake

    def hello(self, prefix=""):
        change = lambda name, value: self.change(prefix + name, self.change(name, value) if prefix else value)
        self.secret = os.urandom(32)
        share = self.change(prefix + "share", x25519(self.secret, (9).to_bytes(32, "little")))
        name = lambda text: block(2, b"\0" + block(2, text))
        extensions = {0: name(b"first.example"), 43: block(1, n16(0x0304)), 10: block(2, n16(29)), 13: block(2, n16(0x0403)),
                      51: block(2, n16(29) + block(2, share))}
        extensions = [(type, data) for type, data in extensions.items() if type not in change("left out", [])]
        extensions = self.change(prefix + "extensions", self.change("always", extensions))
        self.send(prefix + "hello", message(
            1, n16(change("version", 0x0303)), os.urandom(32), block(1, change("session", b"s" * 32)), block(2, change("suites", n16(0x1303))),
            block(1, change("compressions", b"\0")), block(2, *(n16(type) + block(2, data) for type, data in extensions))))

    def run(self):
        self.hello()
        self.before("answer")
        answer = self.receive_message(2)
        if answer[2:34] == sha(b"HelloRetryRequest"):
            assert answer[-6:] == n16(51) + n16(2) + n16(29), answer
            first = self.transcript[:-len(answer) - 4]
            self.transcript = message(254, sha(first)) + self.transcript[len(first):]
            self.hello("second ")
            answer = self.receive_message(2)
            assert answer[2:34] != sha(b"HelloRetryRequest"), "the server asks again twice"
            self.was_asked_again = True
        session = self.change("session", b"s" * 32)
        assert answer[:2] == b"\3\3" and answer[34:] == block(1, session) + n16(0x1303) + b"\0" + block(
            2, n16(43) + block(2, n16(0x0304)), n16(51) + block(2, n16(29) + block(2, answer[-32:]))), answer
        zeros, nothing = bytes(32), sha(b"")
        derive = lambda key, label: expand_label(key, label, sha(self.transcript))
        handshake = mac(expand_label(mac(zeros, zeros), b"derived", nothing), x25519(self.secret, answer[-32:]))
        own, other = derive(handshake, b"c hs traffic"), derive(handshake, b"s hs traffic")
        self.reading = Direction(secret=other)
        self.before("keys")
        self.writing = Direction(secret=own) if self.change("encryption", True) else None
        self.answers = self.receive_message(8)
        self.certificates = self.receive_message(11)
        self.receive_message(15)
        expected = mac(expand_label(other, b"finished"), sha(self.transcript))
        assert self.receive_message(20) == expected, "the server has a wrong 'finished'"
        assert not self.messages
        main = mac(expand_label(handshake, b"derived", nothing), zeros)
        own_main, other_main = derive(main, b"c ap traffic"), derive(main, b"s ap traffic")
        finished = mac(expand_label(own, b"finished"), sha(self.transcript))
        self.send("finished", message(20, self.change("finished data", finished)))
        self.writing, self.reading = Direction(secret=own_main), Direction(secret=other_main)

        # The server sends everything back.
        self.before("data")
        for data in b"hello", os.urandom(1000):
            self.record(23, data, self.change("padding", 0))
            answer = b""
            while len(answer) < len(data):
                type, part = self.receive()
                if type == 22:  # it has new keys too, because we have asked for that
                    assert part == message(24, b"\0")
                    self.reading = self.reading.following()
                    continue
                assert type == 23
                answer += part
            assert answer == data
        self.before("end")
        self.record(21, b"\1\0")
        assert self.receive() == (21, b"\1\0"), "the server does not announce the end"


def with_client(changes, alert=None, log=None, ends=False):
    """Without an alert everything must work. `ends`: the connection must end in any way."""
    def change(name, value):
        new = changes.get(name, value)
        return new(value) if callable(new) and not name.startswith("before ") else new

    def test():
        with Running() as running:
            one = Client(running.port, change)
            try:
                one.run()
                assert alert is None and not ends, "the server has not noticed it"
            except Alert as problem:
                assert ends or problem.args[0] == alert, f"alert {problem} instead of {alert}"
            except (EOFError, ConnectionResetError, AssertionError) as problem:
                if not ends or "noticed" in str(problem):
                    raise
            finally:
                one.connection.close()
            if log:
                running.log(log)
    return test


add = lambda *new: lambda old: old + list(new)
replace = lambda type, data: lambda old: [(t, data if t == type else d) for t, d in old]
raw = lambda *parts: lambda one: one.raw(b"".join(parts))
record = lambda type, data: bytes([type, 3, 3]) + n16(len(data)) + data
send = lambda type, data, padding=0: lambda one: one.record(type, data, padding)
many = lambda count, action: lambda one: [action(one) for _ in range(count)]


def update(is_question, count=1):
    def action(one):
        for _ in range(count):
            one.record(22, message(24, bytes([is_question])))
            one.writing = one.writing.following()
    return action


zero_share, no_shares = bytes(32), {"extensions": replace(51, block(2))}
share = n16(29) + block(2, x25519(b"\1" * 32, (9).to_bytes(32, "little")))
early = record(23, os.urandom(1000))
unexpected, form, changed = "something unexpected", "wrong form", "somebody has changed"
rules = {
    # What must work
    "everything right": ({},),
    "no old look": ({"session": b""},),
    "one byte in each record": ({"record size": 1},),
    "padding": ({"padding": 1000},),
    "unknown things": ({"suites": n16(0x0A0A) + n16(0x1303) + n16(0xC02B), "extensions": add((0x1A1A, b""), (0x2A2A, b"x"))},),
    "no name": ({"left out": [0]},),
    "unknown name": ({"extensions": replace(0, block(2, b"\0" + block(2, b"other.example")))},),
    "asked again": (no_shares,),
    "asked again, no old look": ({**no_shares, "session": b""},),
    "earlier session at the end": ({"extensions": add((45, b"\1\1"), (41, block(2, block(2, b"ticket") + bytes(4)) + block(2, block(1, bytes(32)))))},),
    "change before the hello": ({"before hello": raw(record(20, b"\1"))},),
    "early data": ({"extensions": add((42, b"")), "before answer": raw(early * 20)},),
    "early data, asked again": ({"always": add((42, b"")), "second always": None, "extensions": replace(51, block(2)),
                                 "second extensions": lambda old: [e for e in old if e[0] != 42], "before answer": raw(early * 5)},),
    "new keys": ({"before data": update(0)},),
    "new keys for both": ({"before data": update(1)},),
    "new keys many times": ({"before data": update(1, 20)},),
    "empty records": ({"before data": many(10, send(23, b""))},),
    # The first message
    "no versions": ({"left out": [43]}, 70, "does not have TLS 1.3"),
    "only 1.2": ({"extensions": replace(43, block(1, n16(0x0303)))}, 70),
    "only 1.4": ({"extensions": replace(43, block(1, n16(0x0305)))}, 70),
    "legacy version 1.3": ({"version": 0x0304}, 70),
    "legacy version 1.0": ({"version": 0x0301}, 70),
    "no groups": ({"left out": [10]}, 109, "left out an extension"),
    "no keys": ({"left out": [51]}, 109),
    "no schemes": ({"left out": [13]}, 109),
    "no common cipher": ({"suites": n16(0xC02B)}, 40, "no common cipher"),
    "no common scheme": ({"extensions": replace(13, block(2, n16(0x0804)))}, 40, "our kind of certificate"),
    "no common group": ({"extensions": lambda old: replace(10, block(2, n16(30)))(replace(51, block(2))(old))}, 40, "no common group"),
    "compression": ({"compressions": b"\1\0"}, 47, "compression"),
    "only compression": ({"compressions": b"\1"}, 47),
    "no compressions": ({"compressions": b""}, 50, form),
    "no ciphers": ({"suites": b""}, 50),
    "half a cipher": ({"suites": b"\x13\3\x13"}, 50),
    "long session": ({"session": bytes(33)}, 50),
    "extension twice": ({"extensions": add((13, block(2, n16(0x0403))))}, 47, "an extension twice"),
    "unknown extension twice": ({"extensions": add((0x1A1A, b""), (0x1A1A, b""))}, 47),
    "earlier session not at the end": ({"extensions": add((41, b""), (45, b""))}, 47, "wrong order"),
    "data after the hello": ({"hello": lambda data: message(1, data[4:] + b"x")}, 50),
    "cut extension": ({"hello": lambda data: message(1, data[4:-len(data) // 3])}, 50),
    "extension longer than the list": ({"hello": lambda data: data.replace(n16(51) + n16(38), n16(51) + n16(39))}, 50),
    "last extension too long": ({"extensions": add((0x1A1A, b"abc")), "hello": lambda data: data.replace(
        n16(0x1A1A) + n16(3), n16(0x1A1A) + n16(4))}, 50),
    "data after the keys": ({"extensions": replace(51, block(2, share) + b"x")}, 50),
    "cut list of protocols": ({"extensions": add((16, block(2, b"\x08http")))}, 50),
    "no extensions": ({"extensions": []}, 70),
    "empty list of groups": ({"extensions": replace(10, block(2))}, 50),
    "half a group": ({"extensions": replace(10, block(2, b"\0"))}, 50),
    "data after the groups": ({"extensions": replace(10, block(2, n16(29)) + b"x")}, 50),
    "short key": ({"share": bytes(31)}, 47, "a wrong key"),
    "zero as the key": ({"share": zero_share}, 47, "a wrong key"),
    "empty key": ({"share": b""}, 50),
    "key twice": ({"extensions": replace(51, block(2, share + share))}, 47, "two keys"),
    "key of another group": ({"extensions": replace(10, block(2, n16(23)))}, 47, "a group that it does not support"),
    "wrong point": ({"extensions": lambda old: replace(10, block(2, n16(23)))(replace(51, block(2, n16(23) + block(2, b"\4" + bytes(64))))(old))}, 47, "a wrong key"),
    "wrong hybrid key": ({"extensions": lambda old: replace(10, block(2, n16(4588)))(replace(51, block(2, n16(4588) + block(2, b"\xff" * 1216)))(old))}, 47, "a wrong key"),
    "short hybrid key": ({"extensions": lambda old: replace(10, block(2, n16(4588)))(replace(51, block(2, n16(4588) + block(2, bytes(1215))))(old))}, 47),
    "no names in the list": ({"extensions": replace(0, block(2))}, 50),
    "two names": ({"extensions": replace(0, block(2, (b"\0" + block(2, b"a")) * 2))}, 50),
    "other kind of name": ({"extensions": replace(0, block(2, b"\1" + block(2, b"a")))}, 50),
    "name with a zero": ({"extensions": replace(0, block(2, b"\0" + block(2, b"first.example\0.evil")))}, 47, "the name"),
    "no protocols in the list": ({"extensions": add((16, block(2)))}, 50),
    "empty protocol": ({"extensions": add((16, block(2, block(1))))}, 50),
    "other protocol": ({"extensions": add((16, block(2, block(1, b"h2"))))}, 120, "no common protocol"),
    "message after the hello": ({"hello": lambda data: data + message(1, b"x")}, 10, "where the key changes"),
    "other message first": ({"hello": message(20, bytes(32))}, 10, unexpected),
    "data first": ({"before hello": raw(record(23, b"data"))}, 10, unexpected),
    "alert first": ({"before hello": raw(record(21, b"\2\x28"))}, None, "refuses the connection", True),
    "too long message": ({"hello": b"\1\1\0\0" + bytes(100)}, 47, "too long"),
    "wrong alert": ({"before hello": raw(record(21, b"\2\x28\0"))}, 50, "an alert has the wrong size"),
    "no TLS": ({"before hello": raw(b"GET / HTTP/1.1\r\n\r\n")}, 10, "does not speak TLS"),
    "too long record": ({"before hello": raw(b"\x16\3\1\xff\xff")}, 22, "too long"),
    "many changes": ({"before hello": raw(record(20, b"\1") * 40)}, 10, "without meaning"),
    "wrong change": ({"before hello": raw(record(20, b"\2"))}, 10, "change cipher spec"),
    "empty record": ({"before hello": raw(record(22, b""))}, 10, "empty record"),
    # After we were asked again
    "asked again, no key": ({**no_shares, "second extensions": replace(51, block(2))}, 47, "not sent the key that we need"),
    "asked again, other cipher": ({**no_shares, "second suites": n16(0x1301)}, 47, "changed its ciphers"),
    "asked again, more keys": ({**no_shares, "second extensions": lambda old: replace(10, block(2, n16(29) + n16(23)))(replace(
        51, block(2, share + n16(23) + block(2, b"\4" + bytes(64))))(old))}, 47, "not sent the key that we need"),
    "asked again, early data": ({**no_shares, "second extensions": add((42, b""))}, 47, "early data again"),
    "asked again, without 1.3": ({**no_shares, "second left out": [43]}, 70),
    "asked again, other message": ({**no_shares, "second hello": message(20, bytes(32))}, 10, unexpected),
    # With the keys
    "wrong finished": ({"finished data": bytes(32)}, 51, changed),
    "short finished": ({"finished data": lambda data: data[:31]}, 51, changed),
    "empty finished": ({"finished data": b""}, 51, changed),
    "message after finished": ({"finished": lambda data: data + message(24, b"\0")}, 10, "where the key changes"),
    "certificate": ({"before finished": send(22, message(11, bytes(4)))}, 10, unexpected),
    "data before finished": ({"before finished": send(23, b"data")}, 10, unexpected),
    "finished in plain text": ({"encryption": False}, 20, changed),
    "plain data": ({"before finished": raw(record(23, b"data"))}, 20, changed),
    "short data": ({"before finished": raw(record(23, b"x"))}, 20, changed),
    "plain alert": ({"before keys": raw(record(21, b"\2\x30"))}, None, "does not know who has signed", True),
    "alert": ({"before finished": send(21, b"\2\x2a")}, None, "does not accept the certificate", True),
    "too much early data": ({"extensions": add((42, b"")), "before answer": raw(record(23, bytes(16000)) * 5)}, 20, changed),
    "early data without the extension": ({"before answer": raw(early)}, 20, changed),
    "only padding": ({"before finished": lambda one: one.raw((lambda d: b"\x17\3\3" + n16(len(d)) + d)(one.writing.crypt(0, bytes(20), True)))}, 20),
    # Later
    "too much in a record": ({"before data": send(23, bytes(16385))}, 22, "a record is too long"),
    "change later": ({"before data": raw(record(20, b"\1"))}, 20, changed),
    "encrypted change": ({"before data": send(20, b"\1")}, 10, unexpected),
    "ticket of a client": ({"before data": send(22, message(4, bytes(8), block(1), block(2, b"x"), n16(0)))}, 10, unexpected),
    "second hello": ({"before data": send(22, message(1, bytes(50)))}, 10, unexpected),
    "wrong new keys": ({"before data": send(22, message(24, b"\2"))}, 47, form),
    "new keys and more": ({"before data": send(22, message(24, b"\0") * 2)}, 10, "where the key changes"),
    "new keys too often": ({"before data": update(0, 40)}, 10, "without meaning"),
    "many empty records": ({"before data": many(40, send(23, b""))}, 10, "without meaning"),
    "repeated record": ({"before data": lambda one: (one.record(23, b""), setattr(one.writing, "sequence", 0), one.record(23, b""))}, 20, changed),
    "cut": ({"before end": lambda one: one.connection.shutdown(socket.SHUT_WR)}, None, "has cut the connection", True),
    "cut in the middle": ({"before finished": lambda one: one.connection.shutdown(socket.SHUT_WR)}, None, "has cut the connection", True),
}
for name, rule in rules.items():
    tests[f"rules {name}"] = with_client(*rule)

# Any change of a message must end in an error, and never in a crash.
for name in "hello", "finished":
    for i in range(40):
        at, bit = int.from_bytes(sha(f"{name} {i}".encode())[:4], "big"), 1 << i % 8
        flip = lambda data, at=at, bit=bit: bytes(b ^ bit if k == at % len(data) else b for k, b in enumerate(data))
        cut = lambda data, i=i: data[:i * len(data) // 40]
        end = lambda one: one.connection.shutdown(socket.SHUT_WR)
        tests[f"changed {name} {i}"] = with_client({name: flip, "before answer" if name == "hello" else "before data": end}, None, "error: ", True)
        if i < 10:
            tests[f"cut {name} {i}"] = with_client({name: cut, "before answer" if name == "hello" else "before data": end}, None, "error: ", True)

wanted = sys.argv[1] if len(sys.argv) > 1 else ""
selected = {name: test for name, test in tests.items() if wanted in name}


def run(item):
    try:
        item[1]()
    except Exception as problem:
        return item[0], f"{type(problem).__name__}: {problem}"
    return item[0], None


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
