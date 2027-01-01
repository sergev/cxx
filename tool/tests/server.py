# A web server for the end-to-end tests. Writes the number of its port to `port` and the path of
# each request to `requests`, both in the current directory.
#
#   python3 server.py <directory>
#
# If there is a file `status`, every answer has the status in it. "cut" means that the connection
# is lost after a half of the file.
import http.server
import os
import sys


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        with open("requests", "a") as file:
            file.write(self.path + "\n")
        path = sys.argv[1] + self.path
        status = open("status").read().strip() if os.path.exists("status") else ""
        if status in ("", "cut"):
            code = 200 if os.path.isfile(path) else 404
        else:
            code = int(status)
        data = open(path, "rb").read() if code == 200 else b"an explanation"
        self.send_response(code)
        self.send_header("Content-Length", str(len(data)))
        if code == 302:
            self.send_header("Location", self.path)
        self.end_headers()
        self.wfile.write(data[: len(data) // 2] if status == "cut" else data)

    def log_message(self, *arguments):
        pass


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
with open("port.new", "w") as file:
    file.write(str(server.server_port))
os.rename("port.new", "port")
server.serve_forever()
