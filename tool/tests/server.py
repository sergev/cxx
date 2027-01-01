# A web server for the end-to-end tests. Writes the number of its port to `port` and the path of
# each request to `requests`, both in the current directory.
#
#   python3 server.py <directory> [<certificate and key>]
#
# With a certificate, it speaks HTTPS.
#
# If there is a file `status`, every answer has the status in it. "cut" means that the connection
# is lost after a half of the file, and "once 503" that only the next answer has this status.
import http.server
import io
import os
import ssl
import sys
import zipfile


def read(path):
    """The contents of a file, or None. A missing archive is made from the directory."""
    if os.path.isfile(path):
        return open(path, "rb").read()
    directory = path.removesuffix(".zip")
    if directory == path or not os.path.isdir(directory):
        return None
    name, version = directory.split("/")[-2:]
    data = io.BytesIO()
    with zipfile.ZipFile(data, "w", zipfile.ZIP_DEFLATED) as archive:
        for parent, _, files in os.walk(directory):
            for file in files:
                full = os.path.join(parent, file)
                archive.write(full, f"{name}-{version}/{os.path.relpath(full, directory)}")
    return data.getvalue()


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        with open("requests", "a") as file:
            file.write(self.path + "\n")
        path = sys.argv[1] + self.path
        status = open("status").read().strip() if os.path.exists("status") else ""
        if status.startswith("once "):
            os.remove("status")
            status = status.removeprefix("once ")
        data = read(path)
        if status in ("", "cut"):
            code = 404 if data is None else 200
        else:
            code = int(status)
        if code != 200:
            data = b"an explanation"
        self.send_response(code)
        self.send_header("Content-Length", str(len(data)))
        if code == 302:
            self.send_header("Location", self.path)
        self.end_headers()
        self.wfile.write(data[: len(data) // 2] if status == "cut" else data)

    def log_message(self, *arguments):
        pass


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
if len(sys.argv) > 2:
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(sys.argv[2])
    server.socket = context.wrap_socket(server.socket, server_side=True, do_handshake_on_connect=False)
with open("port.new", "w") as file:
    file.write(str(server.server_port))
os.rename("port.new", "port")
server.serve_forever()
