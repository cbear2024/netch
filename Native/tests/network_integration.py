"""Native C++ transport interoperability and malformed/slow proxy tests.

Only loopback is used. Supply a trusted sing-box executable explicitly.
No driver, route, user profile or global proxy settings are modified.
"""
from __future__ import annotations
import argparse
import contextlib
import hashlib
import json
import socket
import socketserver
import struct
import subprocess
import tempfile
import threading
import time
from pathlib import Path

USER, PASSWORD = "test-user", "test-password"


def exact(sock, size):
    result = b""
    while len(result) < size:
        data = sock.recv(size - len(result))
        if not data:
            raise EOFError()
        result += data
    return result


def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def run_native(executable, host, port, mode, username=USER, password=PASSWORD):
    result = subprocess.run([str(executable), host, str(port), username, password, mode],
                            capture_output=True, text=True, timeout=25,
                            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
    print(result.stdout, end="", flush=True)
    if result.returncode:
        raise RuntimeError(f"Native test exit {result.returncode}: {result.stderr.strip()}")


@contextlib.contextmanager
def core_fixture(core, authenticated=True):
    with tempfile.TemporaryDirectory(prefix="netch-native-io-") as directory:
        port = free_port()
        inbound = {"type": "socks", "listen": "127.0.0.1", "listen_port": port}
        if authenticated:
            inbound["users"] = [{"username": USER, "password": PASSWORD}]
        config = {"log": {"level": "error"}, "inbounds": [inbound],
                  "outbounds": [{"type": "direct", "tag": "direct"}], "route": {"final": "direct"}}
        path = Path(directory) / "config.json"
        path.write_text(json.dumps(config), encoding="utf-8")
        subprocess.run([str(core), "check", "-c", str(path)], check=True, capture_output=True, timeout=5)
        log_path = Path(directory) / "core.log"
        log = log_path.open("wb")
        process = subprocess.Popen([str(core), "run", "-c", str(path)], stdout=log,
                                   stderr=log, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        try:
            for _ in range(100):
                if process.poll() is not None:
                    raise RuntimeError("Test core exited before readiness")
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=.1):
                        break
                except OSError:
                    time.sleep(.02)
            else:
                raise TimeoutError("Test core did not listen")
            yield port
        except Exception:
            log.flush()
            print(log_path.read_bytes()[-3500:].decode("utf-8", errors="replace"), flush=True)
            raise
        finally:
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=3)
            log.close()


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        owner = self.server.owner
        self.request.settimeout(4)
        with owner.lock:
            owner.controls.append(self.request)
        try:
            version, count = exact(self.request, 2)
            methods = exact(self.request, count)
            assert version == 5
            if owner.mode == "stall":
                owner.finished.wait(4)
                return
            if owner.mode == "bad-version":
                self.send(b"\x04\x02")
                return
            method = 2 if 2 in methods else 0
            self.send(bytes([5, method]))
            if method == 2:
                assert exact(self.request, 1) == b"\x01"
                username = exact(self.request, exact(self.request, 1)[0])
                password = exact(self.request, exact(self.request, 1)[0])
                assert username == USER.encode() and password == PASSWORD.encode()
                self.send(bytes([1, 1 if owner.mode == "bad-auth" else 0]))
                if owner.mode == "bad-auth":
                    return
            header = exact(self.request, 4)
            assert header[:3] == b"\x05\x03\x00"
            if header[3] == 1:
                exact(self.request, 6)
            elif header[3] == 4:
                exact(self.request, 18)
            else:
                exact(self.request, exact(self.request, 1)[0] + 2)
            if owner.mode == "denied":
                self.send(b"\x05\x07\x00\x01")
                return
            port = 0 if owner.mode == "zero-port" else owner.udp.getsockname()[1]
            if owner.mode == "relay-domain":
                self.send(b"\x05\x00\x00\x03\x09localhost" + struct.pack("!H", port))
            else:
                self.send(b"\x05\x00\x00\x01\x00\x00\x00\x00" + struct.pack("!H", port))
            if owner.mode != "control-close":
                self.request.recv(1)
        except (OSError, EOFError):
            pass

    def send(self, data):
        if self.server.owner.mode == "fragmented":
            for byte in data:
                self.request.sendall(bytes([byte]))
                time.sleep(.002)
        else:
            self.request.sendall(data)


class MockProxy:
    def __init__(self, mode):
        self.mode = mode
        self.finished = threading.Event()
        self.lock = threading.Lock()
        self.controls = []
        self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.udp.bind(("127.0.0.1", 0))
        self.udp.settimeout(.1)
        self.server = socketserver.ThreadingTCPServer(("127.0.0.1", 0), Handler)
        self.server.daemon_threads = True
        self.server.owner = self
        self.tcp_thread = threading.Thread(target=self.server.serve_forever)
        self.udp_thread = threading.Thread(target=self.relay)

    def relay(self):
        while not self.finished.is_set():
            try:
                wire, peer = self.udp.recvfrom(65535)
                if self.mode == "malformed":
                    reserved = bytearray(wire); reserved[0] = 1
                    fragmented = bytearray(wire); fragmented[2] = 1
                    for bad in (wire[:3], reserved, fragmented):
                        self.udp.sendto(bad, peer)
                    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as unrelated:
                        unrelated.sendto(wire, peer)
                self.udp.sendto(wire, peer)
            except socket.timeout:
                continue
            except OSError:
                return

    def __enter__(self):
        self.tcp_thread.start(); self.udp_thread.start()
        return self.server.server_address[1]

    def __exit__(self, *_):
        self.finished.set()
        with self.lock:
            for client in self.controls:
                try:
                    client.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
        self.server.shutdown(); self.server.server_close(); self.udp.close()
        self.tcp_thread.join(timeout=2); self.udp_thread.join(timeout=2)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--test", type=Path, required=True)
    parser.add_argument("--core", type=Path, required=True)
    parser.add_argument("--redirector", type=Path)
    args = parser.parse_args()
    args.test, args.core = args.test.resolve(), args.core.resolve()
    print("Core SHA256:", hashlib.sha256(args.core.read_bytes()).hexdigest(), flush=True)
    with core_fixture(args.core) as port:
        run_native(args.test, "localhost", port, "normal")
        if args.redirector:
            result = subprocess.run([str(args.redirector.resolve()), str(port), USER, PASSWORD], capture_output=True, text=True, timeout=20)
            if result.returncode:
                raise RuntimeError(result.stdout + result.stderr)
            print("\n".join(line for line in result.stdout.splitlines() if line.startswith("PASS")), flush=True)
        # Keep the external-core size limitation visible. A core that fixes it
        # is also acceptable; never confuse this probe with native codec support.
        try:
            run_native(args.test, "127.0.0.1", port, "full")
            print("OBSERVED external core relayed 65400-byte UDP", flush=True)
        except RuntimeError as error:
            if "payload=65400" not in str(error):
                raise
            print("OBSERVED external core did not relay 65400-byte UDP; full-size mock/native tests are separate", flush=True)
        run_native(args.test, "127.0.0.1", port, "failure", password="wrong-test-password")
    with core_fixture(args.core, authenticated=False) as port:
        run_native(args.test, "127.0.0.1", port, "udp", "", "")
    for mode in ("fragmented", "relay-domain", "malformed"):
        with MockProxy(mode) as port:
            run_native(args.test, "127.0.0.1", port, "full")
        print("PASS mock", mode, flush=True)
    for mode in ("stall", "bad-version", "bad-auth", "denied", "zero-port", "control-close"):
        with MockProxy(mode) as port:
            run_native(args.test, "127.0.0.1", port, "failure")
            if mode == "stall":
                run_native(args.test, "127.0.0.1", port, "stop")
        print("PASS mock", mode, flush=True)


if __name__ == "__main__":
    main()
