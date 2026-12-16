"""Direct cable lab: receive board HTTP on Ethernet and forward to the local WLAN endpoint."""
import argparse
import http.client
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import sqlite3
from threading import Thread
from lab_server import Handler


class Relay(BaseHTTPRequestHandler):
    def do_POST(self):
        cfg = self.server.cfg
        if self.client_address[0] != cfg.board or self.path != "/samples":
            self.send_error(403)
            return
        try:
            size = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            size = 0
        if not 0 < size <= 512:
            self.send_error(400)
            return
        connection = http.client.HTTPConnection(cfg.host, cfg.port, timeout=3)
        try:
            connection.request("POST", "/samples", self.rfile.read(size),
                               {"Content-Type": "application/json"})
            status = connection.getresponse().status
        except (OSError, http.client.HTTPException):
            status = 502
        finally:
            connection.close()
        self.send_response(status)
        self.send_header("Content-Length", "0")
        self.end_headers()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--board", default="169.254.29.48")
    parser.add_argument("--ethernet", default="169.254.29.47")
    parser.add_argument("--host", default="192.168.31.109")
    parser.add_argument("--port", default=8080, type=int)
    parser.add_argument("--db", default=Path("build/lan-samples.sqlite"), type=Path)
    args = parser.parse_args()
    with sqlite3.connect(args.db) as db:
        db.execute("CREATE TABLE IF NOT EXISTS sample (device TEXT, boot INTEGER, "
                   "seq INTEGER, payload TEXT, PRIMARY KEY (device, boot, seq))")
    with ThreadingHTTPServer((args.host, args.port), Handler) as app, \
            ThreadingHTTPServer((args.ethernet, args.port), Relay) as relay:
        app.database = args.db
        app.firmware = Path("build/LAN-Release/EnvMonitor_F407.env")
        relay.cfg = args
        Thread(target=app.serve_forever, daemon=True).start()
        print(f"{args.board} -> {args.ethernet} -> http://{args.host}:{args.port}/samples", flush=True)
        relay.serve_forever()


if __name__ == "__main__":
    main()
