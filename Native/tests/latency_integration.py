"""Real sing-box + HTTP fixtures. No private subscription, driver or route changes."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import queue
import selectors
import socket
import socketserver
import ssl
import subprocess
import tempfile
import threading
import time

import psutil

parser = argparse.ArgumentParser()
parser.add_argument("--worker", required=True, type=Path)
parser.add_argument("--core", required=True, type=Path)
parser.add_argument("--public-link", action="store_true", help="Also test the default public HTTPS endpoint through a direct profile")
args = parser.parse_args()
hits = []


class HttpFixture(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *_):
        pass

    def do_GET(self):
        hits.append(self.path)
        if self.path == "/stall":
            time.sleep(2)
        if self.path == "/delay":
            time.sleep(0.15)
        try:
            if self.path == "/bad":
                self.wfile.write(b"invalid http\r\n\r\n")
            else:
                self.send_response(302 if self.path == "/redirect" else 204)
                self.send_header("Connection", "close")
                self.send_header("Content-Length", "0")
                if self.path == "/redirect":
                    self.send_header("Location", "/delay")
                self.end_headers()
        except (OSError, ConnectionError):
            pass
        self.close_connection = True


def exact(sock, size):
    data = b""
    while len(data) < size:
        part = sock.recv(size - len(data))
        if not part:
            raise ConnectionError("closed")
        data += part
    return data


class ProxyServer(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True
    mode = "ok"
    connected = 0


class ProxyFixture(socketserver.BaseRequestHandler):
    def handle(self):
        sock = self.request
        sock.settimeout(3)
        try:
            hello = exact(sock, 2)
            methods = exact(sock, hello[1])
            assert 0 in methods
            sock.sendall(b"\x05\x00")
            head = exact(sock, 4)
            if head[3] == 1:
                host = socket.inet_ntop(socket.AF_INET, exact(sock, 4))
            elif head[3] == 4:
                host = socket.inet_ntop(socket.AF_INET6, exact(sock, 16))
            else:
                host = exact(sock, exact(sock, 1)[0]).decode()
            port = int.from_bytes(exact(sock, 2), "big")
            self.server.connected += 1
            if self.server.mode == "deny":
                sock.sendall(bytes.fromhex("05050001000000000000"))
                return
            with socket.create_connection((host, port), timeout=3) as upstream:
                time.sleep(0.1)
                sock.sendall(bytes.fromhex("050000017f0000011234"))
                with selectors.DefaultSelector() as selector:
                    selector.register(sock, selectors.EVENT_READ, upstream)
                    selector.register(upstream, selectors.EVENT_READ, sock)
                    while True:
                        ready = selector.select(3)
                        if not ready:
                            return
                        for key, _ in ready:
                            data = key.fileobj.recv(65536)
                            if not data:
                                return
                            key.data.sendall(data)
        except (OSError, ConnectionError):
            pass


http = ThreadingHTTPServer(("127.0.0.1", 0), HttpFixture)
threading.Thread(target=http.serve_forever, daemon=True).start()
proxy = ProxyServer(("127.0.0.1", 0), ProxyFixture)
threading.Thread(target=proxy.serve_forever, daemon=True).start()
tls = ThreadingHTTPServer(("127.0.0.1", 0), HttpFixture)
context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
fixtures = Path(__file__).resolve().parent / "fixtures"
context.load_cert_chain(fixtures / "latency-cert.pem", fixtures / "latency-key.pem")
tls.socket = context.wrap_socket(tls.socket, server_side=True)
threading.Thread(target=tls.serve_forever, daemon=True).start()


def launch(profile, target, timeout=1200):
    process = subprocess.Popen([str(args.worker.resolve())], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    process.stdin.write(json.dumps(dict(core=str(args.core.resolve()), profile=str(profile), target=target, timeoutMs=timeout)).encode() + b"\n")
    process.stdin.flush()
    events = queue.Queue()

    def read():
        for line in process.stdout:
            events.put(json.loads(line))

    threading.Thread(target=read, daemon=True).start()
    return process, events


def run(profile, target, expected, timeout=1200, cancel=False, kill=False):
    process, events = launch(profile, target, timeout)
    result = None
    child = None
    private_config = None
    deadline = time.monotonic() + 35
    try:
        while time.monotonic() < deadline:
            event = events.get(timeout=max(0.1, deadline - time.monotonic()))
            if event["state"] == "ready":
                child = psutil.Process(int(event["corePid"]))
                command = child.cmdline()
                private_config = Path(command[command.index("-c") + 1])
                if cancel:
                    time.sleep(0.1)
                    process.stdin.write(b"stop\n")
                    process.stdin.flush()
                if kill:
                    process.kill()
                    break
            elif event["state"] == "latency_result":
                result = event
                break
            elif event["state"] == "failed":
                raise AssertionError(event["detail"])
        code = process.wait(timeout=5)
        if not kill:
            assert code == 0, code
            assert result is not None and result["category"] == expected, result
            assert ("latencyMs" in result) == result["ok"], result
            assert not private_config.exists(), "normal test left its private credentials"
        if child:
            child.wait(timeout=4)
        assert not process.stderr.read(), "unexpected worker stderr"
        return result
    finally:
        if process.poll() is None:
            process.kill()
            process.wait(timeout=5)
        if child:
            child.wait(timeout=4)
        process.stdin.close()
        # Abrupt process death cannot run QTemporaryDir's destructor. This is our
        # owned fixture; remove its file/dir after checking descendant cleanup.
        if kill and private_config and private_config.exists():
            private_config.unlink()
            private_config.parent.rmdir()


try:
    with tempfile.TemporaryDirectory(prefix="netch-link-") as tmp:
        direct = Path(tmp) / "direct.json"
        direct.write_text(json.dumps(dict(name="Direct fixture", protocol="direct", outbound=dict(type="direct"))), encoding="utf-8")
        via = Path(tmp) / "socks.json"
        via.write_text(json.dumps(dict(name="Proxy fixture", protocol="socks", outbound=dict(type="socks", server="127.0.0.1", server_port=proxy.server_address[1], version="5"))), encoding="utf-8")
        target = f"http://127.0.0.1:{http.server_port}"
        measured = run(direct, target + "/delay", "success")
        assert measured["latencyMs"] >= 120, measured
        relayed = run(via, target + "/delay", "success")
        assert relayed["latencyMs"] >= 200 and proxy.connected > 0, relayed
        before = len(hits)
        proxy.mode = "deny"
        run(via, target + "/delay", "connection_failed")
        assert len(hits) == before, "failed node silently fell back to direct access"
        proxy.mode = "ok"
        run(direct, target + "/redirect", "http_status")
        run(direct, target + "/bad", "invalid_response")
        run(direct, target + "/stall", "timeout", timeout=200)
        run(direct, f"https://127.0.0.1:{tls.server_port}/delay", "tls_error")
        run(direct, target + "/stall", "cancelled", cancel=True)
        run(direct, target + "/stall", None, kill=True)
        if args.public_link:
            public = run(direct, "https://www.gstatic.com/generate_204", "success", timeout=15000)
            print("Public HTTPS direct-profile observation:", round(public["latencyMs"], 1), "ms; HTTP", public["httpStatus"])
    print("PASS: real sing-box direct/proxy timing, no-direct-fallback, HTTP errors, timeout, TLS rejection, cancellation, and owned core cleanup")
finally:
    for server in (http, proxy, tls):
        server.shutdown()
        server.server_close()
