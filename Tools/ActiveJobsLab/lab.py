#!/usr/bin/env python3
"""Build and run the local, fixture-only Active Jobs Lab."""
import argparse
from http.server import HTTPServer
import json
import mimetypes
from pathlib import Path
import re
import subprocess
import sys
import tempfile
from urllib.parse import urlsplit


LAB = Path(__file__).resolve().parent
sys.dont_write_bytecode = True
sys.path.insert(0, str(LAB.parent))
from ContractAcceptanceLab.lab import Handler as FixtureBridge, build  # noqa: E402


MARKET = LAB.parent / "FreightMarketUI"
ACTIONS = {
    "scenario", "select", "import", "up", "down", "optimize", "candidate", "advance", "arrive",
    "pickup", "deliver", "return", "inspect", "cancel", "route", "vehicle", "replay", "reprice", "restore",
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


class Handler(FixtureBridge):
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
            if not 0 < length <= 32000:
                raise ValueError("Invalid request length")
            body = json.loads(self.rfile.read(length))
            command = body["command"]
            value = body.get("value", "")
            if command not in ACTIONS or not isinstance(value, str) or not re.fullmatch(r"[a-zA-Z0-9 .+/\-]{0,30000}", value):
                raise ValueError("Invalid command")
        except (ValueError, KeyError, TypeError, AttributeError):
            self.json_error(400, "Invalid action")
            return
        self.engine(command, value)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8771)
    parser.add_argument("--verify", action="store_true", help="Run the C++ fixture and component tests")
    parser.add_argument("--benchmark-planning", action="store_true", help="Run the portable planner comparison")
    parser.add_argument("--benchmark-fixture", action="store_true", help="Time the portable fixture workflow")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="star-active-jobs-") as directory:
        binary = Path(directory) / "active-jobs-lab.exe"
        build(LAB / "lab.cpp", binary)
        if args.benchmark_fixture:
            return subprocess.run([binary, "--benchmark"], check=True).returncode
        if args.verify or args.benchmark_planning:
            for name in ("objectives", "planning"):
                test_binary = Path(directory) / f"{name}.exe"
                build(LAB / "tests" / f"{name}.cpp", test_binary)
                command = [test_binary]
                if args.benchmark_planning and name == "planning":
                    command.append("--benchmark")
                subprocess.run(command, check=True)
            return subprocess.run([binary, "--verify"], check=True).returncode
        with subprocess.Popen([binary], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, encoding="utf-8") as process:
            try:
                with HTTPServer(("127.0.0.1", args.port), Handler) as server:
                    port = server.server_address[1]
                    server.local_hosts = {f"127.0.0.1:{port}", f"localhost:{port}"}
                    server.process = process
                    print(f"Active Jobs Lab at http://127.0.0.1:{port}", flush=True)
                    server.serve_forever()
            except KeyboardInterrupt:
                pass
            finally:
                process.stdin.close()
                process.wait(timeout=5)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
