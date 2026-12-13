#!/usr/bin/env python3
"""Build and run the local, fixture-only Contract Acceptance Lab."""
import argparse
import json
import mimetypes
import os
from pathlib import Path
import re
import subprocess
import tempfile
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlsplit


LAB = Path(__file__).resolve().parent
MARKET = LAB.parent / "FreightMarketUI"
ACTIONS = {
    "preview", "accept", "repeat", "npc", "cancel", "reprice", "expire", "inventory",
    "equipment", "license", "restore", "reset",
}
FILES = {
    "/": LAB / "index.html",
    "/lab.mjs": LAB / "lab.mjs",
    "/lab.css": LAB / "lab.css",
    "/styles/tokens.css": MARKET / "styles" / "tokens.css",
    "/assets/IBMPlexSans_400Regular.ttf": MARKET / "assets" / "IBMPlexSans_400Regular.ttf",
    "/assets/IBMPlexSans_700Bold.ttf": MARKET / "assets" / "IBMPlexSans_700Bold.ttf",
}
JSON_TYPE = "application/json"


class Handler(BaseHTTPRequestHandler):
    def send_bytes(self, status, content, mime=JSON_TYPE):
        self.send_response(status)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(content)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        self.wfile.write(content)

    def json_error(self, code, error):
        self.send_bytes(code, json.dumps({"error": error}).encode("utf-8"))

    def local_request(self):
        return self.headers.get("Host") in self.server.local_hosts

    def engine(self, command, value=""):
        process = self.server.process
        try:
            process.stdin.write(f'{command} "{value}"\n')
            process.stdin.flush()
            payload = process.stdout.readline()
            if payload:
                self.send_bytes(200, payload.encode("utf-8"))
            else:
                self.json_error(503, "Fixture engine stopped")
        except OSError:
            self.json_error(503, "Fixture engine unavailable")

    def do_GET(self):
        if not self.local_request():
            self.json_error(403, "Use the local lab address")
            return
        path = urlsplit(self.path).path
        if path == "/state":
            self.engine("status")
            return
        file = FILES.get(path)
        if file is None or not file.is_file():
            self.json_error(404, "File not available")
            return
        mime = mimetypes.guess_type(file)[0] or "application/octet-stream"
        if path.endswith(".mjs"):
            mime = "text/javascript"
        self.send_bytes(200, file.read_bytes(), mime)

    def do_POST(self):
        if not self.local_request() or self.headers.get("Origin") != f'http://{self.headers.get("Host")}':
            self.json_error(403, "Use the local lab address")
            return
        if self.path != "/action" or self.headers.get_content_type() != JSON_TYPE:
            self.json_error(400, "Expected a lab action")
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 3200:
                raise ValueError("Invalid request length")
            body = json.loads(self.rfile.read(length))
            command = body["command"]
            value = body.get("value", "")
            if command not in ACTIONS or not isinstance(value, str) or not re.fullmatch(r"[a-zA-Z0-9 .+\-]{0,3000}", value):
                raise ValueError("Invalid command")
        except (ValueError, KeyError, TypeError, AttributeError):
            self.json_error(400, "Invalid action")
            return
        self.engine(command, value)


def build(source, output):
    subprocess.run(
        [os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-UNDEBUG", "-Wall", "-Wextra", "-Werror",
         str(source), "-o", str(output)],
        check=True,
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8770)
    parser.add_argument("--verify", action="store_true", help="Run the C++ fixture verification and stress suite")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="star-contract-acceptance-") as directory:
        binary = Path(directory) / "acceptance-lab.exe"
        build(LAB / "lab.cpp", binary)
        if args.verify:
            test = LAB / "tests" / "eligibility.cpp"
            if test.is_file():
                eligibility = Path(directory) / "eligibility.exe"
                build(test, eligibility)
                subprocess.run([eligibility], check=True)
            return subprocess.run([binary, "--verify"], check=True).returncode
        with subprocess.Popen([binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as process:
            try:
                with HTTPServer(("127.0.0.1", args.port), Handler) as server:
                    port = server.server_address[1]
                    server.local_hosts = {f"127.0.0.1:{port}", f"localhost:{port}"}
                    server.process = process
                    print(f"Contract Acceptance Lab at http://127.0.0.1:{port}", flush=True)
                    server.serve_forever()
            except KeyboardInterrupt:
                pass
            finally:
                process.stdin.close()
                process.wait(timeout=5)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
