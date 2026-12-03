import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
import sqlite3


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def end_headers(self):
        self.send_header("Connection", "close")
        self.close_connection = True
        super().end_headers()

    def do_POST(self):
        if self.path != "/samples":
            self.send_error(404)
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 512:
                raise ValueError("invalid length")
            sample = json.loads(self.rfile.read(length))
            device, boot, seq = sample["id"], sample["boot"], sample["seq"]
            if (not isinstance(device, str) or not 0 < len(device) <= 64 or
                    any(type(value) is not int or not 0 < value <= 0xFFFFFFFF
                        for value in (boot, seq))):
                raise ValueError("invalid sample ID")
            with sqlite3.connect(self.server.database) as database:
                database.execute("INSERT OR IGNORE INTO sample VALUES (?, ?, ?, ?)",
                                 (device, boot, seq, json.dumps(sample)))
        except (KeyError, ValueError, TypeError):
            self.send_error(400)
            return
        self.send_response(204)
        self.end_headers()

    def do_GET(self):
        if self.path == "/samples":
            with sqlite3.connect(self.server.database) as database:
                rows = database.execute("SELECT payload FROM sample ORDER BY rowid DESC LIMIT 100")
                payload = json.dumps([json.loads(row[0]) for row in rows]).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)
            return
        if self.path != "/firmware.env":
            self.send_error(404)
            return
        try:
            payload = self.server.firmware.read_bytes()
        except OSError:
            self.send_error(404)
            return
        start = 0
        request_range = self.headers.get("Range")
        if request_range is not None:
            match = re.fullmatch(r"bytes=(\d+)-", request_range)
            if not match or (start := int(match[1])) >= len(payload):
                self.send_error(416)
                return
        self.send_response(206 if request_range else 200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(len(payload) - start))
        if request_range:
            self.send_header("Content-Range", f"bytes {start}-{len(payload) - 1}/{len(payload)}")
        self.end_headers()
        self.wfile.write(payload[start:])


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--db", type=Path, default=Path("build/samples.sqlite"))
    parser.add_argument("--firmware", type=Path, default=Path("build/Release/EnvMonitor_F407.env"))
    args = parser.parse_args()
    with sqlite3.connect(args.db) as database:
        database.execute("CREATE TABLE IF NOT EXISTS sample (device TEXT, boot INTEGER, "
                         "seq INTEGER, payload TEXT, PRIMARY KEY (device, boot, seq))")
    with ThreadingHTTPServer((args.host, args.port), Handler) as server:
        server.database = args.db
        server.firmware = args.firmware
        server.serve_forever()


if __name__ == "__main__":
    main()
