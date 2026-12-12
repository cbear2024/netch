"""Explicit, local-only integration against a caller-supplied trusted sing-box.

Requires Python 3.10+ and psutil. Does not touch routes/drivers or user settings.
Reads the owned test child's private config only to authenticate real relay probes;
credentials are never printed. Never kills processes discovered by executable name.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import queue
import socket
import struct
import subprocess
import tempfile
import threading
import time
from pathlib import Path

import psutil


def free_port() -> int:
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def exact(sock: socket.socket, count: int) -> bytes:
    data = b""
    while len(data) < count:
        chunk = sock.recv(count - len(data))
        if not chunk:
            raise AssertionError("SOCKS control closed early")
        data += chunk
    return data


def address(sock: socket.socket) -> tuple[str, int]:
    header = exact(sock, 4)
    assert header[:3] == b"\x05\x00\x00", "SOCKS request failed"
    if header[3] == 1:
        host = socket.inet_ntop(socket.AF_INET, exact(sock, 4))
    elif header[3] == 4:
        host = socket.inet_ntop(socket.AF_INET6, exact(sock, 16))
    elif header[3] == 3:
        host = exact(sock, exact(sock, 1)[0]).decode("ascii")
    else:
        raise AssertionError("Unknown SOCKS address")
    return host, struct.unpack("!H", exact(sock, 2))[0]


class Worker:
    def __init__(self, executable: Path, core: Path, profile: Path, port: int | None = None):
        self.process = subprocess.Popen(
            [str(executable), "--core", str(core), "--profile", str(profile), "--port", str(port or free_port())],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        self.events: queue.Queue[dict] = queue.Queue()
        self.child: psutil.Process | None = None
        self.config: Path | None = None
        self.port = 0
        self.auth: dict = {}

        def read_events():
            for line in self.process.stdout:
                self.events.put(json.loads(line))

        threading.Thread(target=read_events, daemon=True).start()

    def expect(self, state: str, timeout: float = 15) -> dict:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            event = self.events.get(timeout=max(0.01, deadline - time.monotonic()))
            if event["state"] == state:
                return event
            if event["state"] == "failed":
                raise AssertionError(event["detail"])
        raise AssertionError(f"Timed out waiting for {state}")

    def ready(self):
        event = self.expect("ready")
        assert event["captureActive"] is False, "Local readiness claimed game capture"
        self.port = event["localPort"]
        self.child = psutil.Process(int(event["corePid"]))
        args = self.child.cmdline()
        self.config = Path(args[args.index("-c") + 1])
        self.auth = json.loads(self.config.read_text(encoding="utf-8"))["inbounds"][0]["users"][0]
        assert self.auth["password"] not in " ".join(args), "Secret in process arguments"

    def control(self) -> socket.socket:
        sock = socket.create_connection(("127.0.0.1", self.port), 3)
        sock.settimeout(3)
        sock.sendall(b"\x05\x01\x02")
        assert exact(sock, 2) == b"\x05\x02"
        user, password = self.auth["username"].encode(), self.auth["password"].encode()
        sock.sendall(b"\x01" + bytes([len(user)]) + user + bytes([len(password)]) + password)
        assert exact(sock, 2) == b"\x01\x00"
        return sock

    def close(self):
        if self.process.poll() is None:
            self.process.stdin.write(b"stop\n")
            self.process.stdin.flush()
        code = self.process.wait(timeout=6)
        assert code == 0, f"Worker stop exit {code}"
        self.assert_reaped()
        if self.config:
            assert not self.config.exists(), "Temporary credentials left after normal stop"

    def assert_reaped(self):
        if self.child:
            try:
                self.child.wait(timeout=4)
            except psutil.TimeoutExpired as error:
                raise AssertionError("Owned core child was orphaned") from error

    def cleanup(self):
        if self.process.poll() is None:
            self.process.kill()
            self.process.wait(timeout=5)
        self.assert_reaped()


def udp_probe(worker: Worker, host: str, payload: bytes):
    family = socket.AF_INET6 if ":" in host else socket.AF_INET
    with socket.socket(family, socket.SOCK_DGRAM) as echo, worker.control() as control:
        echo.bind((host, 0))
        echo.settimeout(3)
        control.sendall(bytes.fromhex("05030001000000000000"))
        relay_host, relay_port = address(control)
        if relay_host in ("0.0.0.0", "::"):
            relay_host = "127.0.0.1"
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
            client.bind(("127.0.0.1", 0))
            client.settimeout(3)
            target = bytes([4 if family == socket.AF_INET6 else 1]) + socket.inet_pton(family, host)
            target += struct.pack("!H", echo.getsockname()[1])
            client.sendto(b"\0\0\0" + target + payload, (relay_host, relay_port))
            packet, peer = echo.recvfrom(65535)
            assert packet == payload, "Outgoing opaque UDP changed"
            echo.sendto(packet, peer)
            reply, _ = client.recvfrom(65535)
            header_size = 22 if family == socket.AF_INET6 else 10
            assert reply[2] == 0 and reply[header_size:] == payload, "Incoming UDP boundary/payload changed"


def tcp_probe(worker: Worker):
    with socket.socket() as echo, worker.control() as control:
        echo.bind(("127.0.0.1", 0))
        echo.listen(1)
        echo.settimeout(3)
        control.sendall(bytes.fromhex("050100017f000001") + struct.pack("!H", echo.getsockname()[1]))
        address(control)
        with echo.accept()[0] as accepted:
            accepted.settimeout(3)
            payload = bytes(range(256)) * 4
            control.sendall(payload)
            assert exact(accepted, len(payload)) == payload
            accepted.sendall(payload)
            assert exact(control, len(payload)) == payload


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--worker", type=Path, required=True)
    parser.add_argument("--core", type=Path, required=True)
    parser.add_argument("--cycles", type=int, default=10)
    args = parser.parse_args()
    args.worker, args.core = args.worker.resolve(), args.core.resolve()
    print("Core SHA256:", hashlib.sha256(args.core.read_bytes()).hexdigest())
    print(subprocess.check_output([str(args.core), "version"], text=True).splitlines()[0])
    with tempfile.TemporaryDirectory(prefix="netch-integration-") as temporary:
        profile = Path(temporary) / "node.json"
        profile.write_text(json.dumps({"name": "loopback", "protocol": "direct", "outbound": {"type": "direct"}}), encoding="utf-8")
        for cycle in range(args.cycles):
            worker = Worker(args.worker, args.core, profile)
            try:
                worker.ready()
                if cycle == 0:
                    tcp_probe(worker)
                    for host in ("127.0.0.1", "::1"):
                        for payload in (b"", b"\x00\xff", bytes(range(256)) * 16):
                            udp_probe(worker, host, payload)
                worker.close()
            finally:
                worker.cleanup()
        print(f"PASS real TCP/UDP dual-stack opaque + empty relay, {args.cycles} start/stop cycles, port/config/child cleanup")
        for action in ("core-crash", "parent-eof", "worker-crash"):
            worker = Worker(args.worker, args.core, profile)
            try:
                worker.ready()
                if action == "core-crash":
                    worker.child.kill()
                    worker.expect("failed")
                elif action == "parent-eof":
                    worker.process.stdin.close()
                else:
                    worker.process.kill()
                worker.process.wait(timeout=6)
                worker.assert_reaped()
                print("PASS", action, "reaped owned children")
            finally:
                worker.cleanup()
        # A foreign listener must not be killed or mistaken for readiness.
        with socket.socket() as occupied:
            occupied.bind(("127.0.0.1", 0))
            occupied.listen(1)
            worker = Worker(args.worker, args.core, profile, occupied.getsockname()[1])
            try:
                worker.expect("failed")
                assert worker.process.wait(timeout=5) != 0
                assert occupied.getsockname()[1] > 0
                print("PASS foreign port refused without killing its owner")
            finally:
                worker.cleanup()
        # The file is valid JSON, but the actual core must reject this schema.
        profile.write_text(json.dumps({"protocol": "direct", "outbound": {"type": "direct", "unknown-test-field": True}}), encoding="utf-8")
        worker = Worker(args.worker, args.core, profile)
        try:
            worker.expect("failed")
            assert worker.process.wait(timeout=5) != 0
            print("PASS actual sing-box check rejection")
        finally:
            worker.cleanup()


if __name__ == "__main__":
    main()
