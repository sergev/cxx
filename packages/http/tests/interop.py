#!/usr/bin/env python3
# Tests the package http with TLS and with a proxy, which the tests in C++ cannot do.
#
#   packages/http/tests/interop.py
#
# Needs OpenSSL and curl. The clients are examples/get.cpp and send.cpp, and the server is
# examples/serve.cpp. CXX_TOOL selects the cxx program.
import base64
import gzip
import http.client
import http.server
import os
import select
import shutil
import signal
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time

package = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
cxx = os.environ.get("CXX_TOOL", os.path.join(package, "../../tool/build/cxx"))
for name in "get", "send", "serve":
    built = subprocess.run([cxx, "run", "--release", "--example", name], cwd=package, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if built.returncode:
        sys.exit(built.stdout.decode())
get, send = (os.path.join(package, "build/example-release", name) for name in ("get", "send"))
directory = tempfile.mkdtemp()
os.chdir(directory)
for name, host in ("good", "localhost"), ("bad", "localhost"):
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", f"{name}.key", "-out", f"{name}.pem",
                    "-days", "30", "-subj", f"/CN={name}", "-addext", f"subjectAltName=DNS:{host},IP:127.0.0.1"],
                   check=True, stderr=subprocess.DEVNULL)

page = os.urandom(200000)
seen = []  # what servers and proxies were asked


class Server(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self):
        seen.append(("GET", self.path, self.headers.get("Proxy-Authorization"), self.headers["Host"]))
        if self.path.startswith("/to/"):
            self.send_response(302)
            self.send_header("Location", self.path[4:])
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        self.send_response(200)
        if self.path != "/cut":
            self.send_header("Content-Length", str(len(page)))
        self.end_headers()
        self.wfile.write(page)
        if self.path == "/cut":  # without saying that this is the end
            self.wfile.flush()
            os.close(os.dup(self.connection.fileno()))
            socket.socket(fileno=self.connection.detach()).shutdown(socket.SHUT_RDWR)
            self.close_connection = True

    def answer(self):
        """Gives back the method and the body, compressed if the client wants it."""
        seen.append((self.command, self.path, None, self.headers["Host"]))
        if self.path == "/refused":  # without reading the body
            self.send_response(413)
            self.send_header("Content-Length", "0")
            self.end_headers()
            self.close_connection = True
            self.wfile.flush()
            self.connection.settimeout(0.5)  # as nginx does, so that the answer is not lost
            try:
                while self.connection.recv(65536):
                    pass
            except OSError:
                pass
            return
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if self.path.startswith("/to/"):
            self.send_response(int(self.path[4:7]))
            self.send_header("Location", self.path[7:])
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        body = self.command.encode() + b" " + body
        self.send_response(200)
        if "gzip" in self.headers.get("Accept-Encoding", ""):
            body = gzip.compress(body)
            self.send_header("Content-Encoding", "gzip")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    do_POST = do_PUT = do_DELETE = do_HEAD = do_PATCH = do_OPTIONS = answer

    def log_message(self, *arguments):
        pass


class Proxy(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def is_allowed(self):
        seen.append((self.command, self.path, self.headers.get("Proxy-Authorization"), self.headers["Host"]))
        wanted = "Basic " + base64.b64encode(b"me:p@ss/").decode()
        if self.server.has_password and self.headers.get("Proxy-Authorization") != wanted:
            self.send_response(407)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return False
        return True

    def do_CONNECT(self):
        if not self.is_allowed():
            return
        host, port = self.path.rsplit(":", 1)
        if host == "refused.example":
            self.send_error(502)
            return
        with socket.create_connection((host, int(port))) as target:
            self.send_response(200)
            self.end_headers()
            pairs = {self.connection: target, target: self.connection}
            while True:
                for ready in select.select(list(pairs), [], [], 10)[0]:
                    data = ready.recv(65536)
                    if not data:
                        self.close_connection = True
                        return
                    pairs[ready].sendall(data)

    def do_GET(self):
        if self.is_allowed():
            self.send_response(200)
            self.send_header("Content-Length", "5")
            self.end_headers()
            self.wfile.write(b"proxy")

    def log_message(self, *arguments):
        pass


class Quiet(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, *arguments):  # the client has gone away
        pass


def start(handler, certificate=None, has_password=False):
    server = Quiet(("127.0.0.1", 0), handler)
    server.has_password = has_password
    if certificate:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(f"{certificate}.pem", f"{certificate}.key")
        server.socket = context.wrap_socket(server.socket, server_side=True, do_handshake_on_connect=False)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server.server_port


plain, secure, false = start(Server), start(Server, "good"), start(Server, "bad")
proxy, closed_proxy = start(Proxy), start(Proxy, has_password=True)
silent = socket.create_server(("127.0.0.1", 0))  # accepts a connection, and then does nothing
failed = count = 0
# This takes 10 seconds, so do the rest in the meantime.
waiting_since = time.monotonic()
waiting = subprocess.Popen([get, f"https://127.0.0.1:{silent.getsockname()[1]}/"], stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                           env={**os.environ, "SSL_CERT_FILE": "good.pem", "no_proxy": "*"})


def check(name, address, expected, requests=None, command=(), **variables):
    """`expected` is the file, or a part of the error."""
    global failed, count
    seen.clear()
    environment = {"PATH": os.environ["PATH"], "HOME": directory, "SSL_CERT_FILE": "good.pem", **variables}
    result = subprocess.run([*(command[:2] or [get]), address, *command[2:]], env=environment, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=60)
    error = result.stderr.decode()
    is_good = result.returncode == 0 and result.stdout == expected if isinstance(expected, bytes) else \
        result.returncode == 1 and expected in error
    if requests is not None and [f"{method} {path}" for method, path, *_ in seen] != requests:
        is_good = False
    count += 1
    if not is_good:
        failed += 1
        print(f"FAILED {name}: status {result.returncode}, {len(result.stdout)} bytes, {error.strip()}, {seen}")


s, h = f"https://localhost:{secure}", f"http://localhost:{plain}"
check("secure", s + "/page", page, ["GET /page"])
check("address instead of a name", f"https://127.0.0.1:{secure}/page", page)
check("to another file", f"{s}/to/{s}/page", page, [f"GET /to/{s}/page", "GET /page"])
check("to a secure one", f"{h}/to/{s}/page", page)
check("to an insecure one", f"{s}/to/{h}/page", "a place without a secure connection", [f"GET /to/{h}/page"])
check("false server", f"https://localhost:{false}/page", "not signed by a known authority", [])
check("to a false server", f"{s}/to/https://localhost:{false}/page", "not signed by a known authority")
check("no TLS", f"https://localhost:{plain}/page", "no secure connection")
check("only TLS", f"http://localhost:{secure}/page", "error:")
check("cut", s + "/cut", "the server has cut the connection")
check("no roots", s + "/page", "cannot read 'nothing.pem'", SSL_CERT_FILE="nothing.pem")
check("unknown host", "https://nowhere.invalid/", "no connection to 'nowhere.invalid'")

p, c = f"http://127.0.0.1:{proxy}", f"http://me:p%40ss%2f@127.0.0.1:{closed_proxy}"
through = [f"CONNECT localhost:{secure}", "GET /page"]
check("proxy", s + "/page", page, through, https_proxy=p)
check("proxy without http://", s + "/page", page, through, HTTPS_PROXY=f"127.0.0.1:{proxy}/")
check("proxy for all", s + "/page", page, through, ALL_PROXY=p)
check("proxy for the other kind", s + "/page", page, ["GET /page"], http_proxy=p)
check("proxy for http", h + "/page", b"proxy", [f"GET {h}/page"], http_proxy=p)
check("variable from a web server", h + "/page", page, ["GET /page"], HTTP_PROXY=p)
check("proxy with a password", s + "/page", page, through, https_proxy=c)
if seen[-1][2] is not None:
    failed += 1
    print("FAILED the server has got the password of the proxy")
check("proxy with a password for http", h + "/page", b"proxy", http_proxy=c)
check("no password", s + "/page", "demands a user name and a password", https_proxy=f"http://127.0.0.1:{closed_proxy}")
check("proxy refuses", "https://refused.example/", "refuses a connection to 'refused.example' with status 502", https_proxy=p)
check("proxy and a false server", f"https://localhost:{false}/page", "not signed by a known authority", https_proxy=p)
check("other kind of proxy", s + "/page", "other kinds are not supported", https_proxy="socks5://127.0.0.1:1")
check("wrong proxy", s + "/page", "the address of the proxy in the environment is not valid", https_proxy="http://:1/")
check("no connection to the proxy", s + "/page", "no connection to the proxy '127.0.0.1'", https_proxy="http://127.0.0.1:1")
for excluded in "localhost", "x,LOCALHOST", "x .localhost", "*":
    check(f"no proxy for {excluded}", s + "/page", page, ["GET /page"], https_proxy=p, no_proxy=excluded)
for other in "x", "host", "ocalhost", "localhost.x", "":
    check(f"proxy in spite of {other}", s + "/page", page, through, https_proxy=p, NO_PROXY=other)
check("no proxy for a part of an address", f"https://127.0.0.1:{secure}/page", page, [f"CONNECT 127.0.0.1:{secure}", "GET /page"],
      https_proxy=p, no_proxy="0.0.1,1")

# Linux allows at most 128 KB for one argument of a program.
text = "h\u00e9llo \U0001f600 " * 10000
assert 100_000 < len(text.encode()) < 128 * 1024
check("POST", s + "/x", f"POST {text}".encode(), ["POST /x"], (send, "POST", text))
check("POST without TLS", h + "/x", f"POST {text}".encode(), ["POST /x"], (send, "POST", text))
check("POST with a proxy", s + "/x", b"POST a", [f"CONNECT localhost:{secure}", "POST /x"], (send, "POST", "a"), https_proxy=p)
check("DELETE", s + "/x", b"DELETE ", ["DELETE /x"], (send, "DELETE"))
check("HEAD", s + "/x", b"", ["HEAD /x"], (send, "HEAD"))
check("PUT to another place", s + "/to/307/y", b"PUT a", ["PUT /to/307/y", "PUT /y"], (send, "PUT", "a"))
check("POST and then GET", s + "/to/303/y", page, ["POST /to/303/y", "GET /y"], (send, "POST", "a"))
check("refused", s + "/refused", "status 413", ["POST /refused"], (send, "POST", text))
check("refused without TLS", h + "/refused", "status 413", ["POST /refused"], (send, "POST", text))

# The server, with curl, Python, and two connections that stay open at the end
serve = subprocess.Popen([os.path.join(package, "build/example-release/serve"), "127.0.0.1:0"], stdout=subprocess.PIPE, text=True)
base = serve.stdout.readline().strip()
port = int(base.rsplit(":", 1)[1].strip("/"))
large = os.urandom(5_000_000)
with open("large", "wb") as file:
    file.write(large)


def curl(name, expected, *arguments):
    global failed, count
    result = subprocess.run(["curl", "-sS", "--max-time", "20", "--noproxy", "*", *arguments], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    count += 1
    if result.returncode or result.stdout != expected:
        failed += 1
        print(f"FAILED {name}: status {result.returncode}, {result.stdout[:200]}, {result.stderr.decode()}")


curl("curl", b"Hello, A & \xc3\xa4!\n" * 2, base + "hello?name=A+%26%20%C3%A4", base + "hello?name=A+%26%20%C3%A4")
curl("curl with HTTP/1.0", b"Hello, world!\n", "-0", base + "hello")
curl("curl with HEAD", b"200 14", "-I", "-o", "head", "-w", "%{http_code} %header{content-length}", base + "hello")
curl("curl sends", large, "--data-binary", "@large", base + "echo")
curl("curl sends pieces", large, "-H", "Transfer-Encoding: chunked", "--data-binary", "@large", base + "echo")
curl("curl without waiting", large, "-H", "Expect:", "--data-binary", "@large", base + "echo")
curl("curl with HTTP/1.0 sends", large, "-0", "--data-binary", "@large", base + "echo")
curl("curl is refused", b"404", "--data-binary", "@large", "-o", "refused", "-w", "%{http_code}", base + "nothing")
curl("curl with ..", b"400", "--path-as-is", "-o", "refused", "-w", "%{http_code}", base + "a/../b")
client = http.client.HTTPConnection("127.0.0.1", port, timeout=20)
for i in range(50):
    client.request("POST", "/echo", body=iter([b"some", b" parts"]) if i % 2 else b"at once", encode_chunked=i % 2 == 1,
                   headers={"Transfer-Encoding": "chunked"} if i % 2 else {})
    answer = client.getresponse().read()
    count += 1
    if answer != (b"some parts" if i % 2 else b"at once"):
        failed += 1
        print(f"FAILED Python {i}: {answer}")

# The same with TLS
for name in "one", "two":
    subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256", "-nodes", "-keyout", f"{name}.key", "-out", f"{name}.pem",
                    "-days", "30", "-subj", f"/CN={name}", "-addext", "subjectAltName=DNS:localhost,IP:127.0.0.1"], check=True, stderr=subprocess.DEVNULL)
for kind in "pem", "key":
    shutil.copy(f"one.{kind}", f"current.{kind}")
secure_serve = subprocess.Popen([os.path.join(package, "build/example-release/serve"), "127.0.0.1:0", "current.pem", "current.key"], stdout=subprocess.PIPE, text=True)
secure_base = secure_serve.stdout.readline().strip()
secure_port = int(secure_base.rsplit(":", 1)[1].strip("/"))


def note(name, problem):
    global failed, count
    count += 1
    if problem:
        failed += 1
        print(f"FAILED {name}: {problem}")


# The curl of macOS has a library without some of this, so a failure to connect there is another thing.
curl("https", b"Hello, A & B!\n" * 2, "--cacert", "one.pem", secure_base + "hello?name=A+%26%20B", secure_base + "hello?name=A+%26%20B")
curl("https sends", large, "--cacert", "one.pem", "--data-binary", "@large", secure_base + "echo")
curl("https sends pieces", large, "--cacert", "one.pem", "-H", "Transfer-Encoding: chunked", "--data-binary", "@large", secure_base + "echo")
curl("https is refused", b"404", "--cacert", "one.pem", "--data-binary", "@large", "-o", "refused", "-w", "%{http_code}", secure_base + "nothing")
check("own client and server", secure_base + "hello", b"Hello, world!\n", SSL_CERT_FILE="one.pem")
check("own client and server, POST", secure_base + "echo", text.encode(), None, (send, "POST", text), SSL_CERT_FILE="one.pem")
trusts = lambda name: ssl.create_default_context(cafile=f"{name}.pem")
client = http.client.HTTPSConnection("127.0.0.1", secure_port, timeout=20, context=trusts("one"))
for i in range(50):
    client.request("POST", "/echo", body=b"at once")
    answer = client.getresponse().read()
    note(f"Python with TLS {i}", None if answer == b"at once" else answer)
with socket.create_connection(("127.0.0.1", secure_port), 20) as plain_connection:  # http:// at the port for https://
    plain_connection.sendall(b"GET / HTTP/1.1\r\nHost: a\r\n\r\n")
    answer = plain_connection.recv(1000)
    note("no TLS", None if answer[:1] == b"\x15" else answer)

# New certificates while it runs, and then damaged ones
for kind in "pem", "key":
    shutil.copy(f"two.{kind}", f"current.{kind}")
secure_serve.send_signal(signal.SIGHUP)
time.sleep(0.5)
curl("new certificate", b"Hello, world!\n", "--cacert", "two.pem", secure_base + "hello")
client.request("GET", "/hello")  # the old connection is still there
note("old connection", None if client.getresponse().read() == b"Hello, world!\n" else "no answer")
with open("current.key", "w") as file:
    file.write("damaged")
secure_serve.send_signal(signal.SIGHUP)
time.sleep(0.5)
curl("damaged certificate", b"Hello, world!\n", "--cacert", "two.pem", secure_base + "hello")
started = time.monotonic()
secure_serve.terminate()
note("end with TLS", None if secure_serve.wait(timeout=20) == 0 and time.monotonic() - started < 3 else "too late")

unused = socket.create_connection(("127.0.0.1", port))
started = time.monotonic()
serve.terminate()
count += 1
if serve.wait(timeout=20) != 0 or time.monotonic() - started > 3:
    failed += 1
    print(f"FAILED the end of the server: {serve.returncode} after {time.monotonic() - started:.1f} seconds")

text = waiting.communicate(timeout=30)[1].decode()
count += 1
if "does not answer in time" not in text or not 9 < time.monotonic() - waiting_since < 15:
    failed += 1
    print(f"FAILED silent server: {text} after {time.monotonic() - waiting_since:.1f} seconds")
os.chdir("/")
shutil.rmtree(directory)
print(f"{count} requests, {failed} failed")
sys.exit(failed > 0)
