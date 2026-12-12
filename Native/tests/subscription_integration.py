"""Loopback subscription retrieval and real sing-box configuration validation.

No private subscription, remote proxy server, elevation or driver is used.
"""
import argparse
import base64
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import subprocess
import tempfile
import threading

parser = argparse.ArgumentParser()
parser.add_argument("--worker", required=True, type=Path)
parser.add_argument("--core", type=Path)
args = parser.parse_args()
uuid = "00000000-0000-4000-8000-000000000001"
pubkey = base64.urlsafe_b64encode(bytes(range(32))).decode().rstrip("=")
links = [
    "ss://YWVzLTEyOC1nY206cDp3@node.example:8388#SS",
    "ss://2022-blake3-aes-128-gcm:AAECAwQFBgcICQoLDA0ODw%3D%3D@node.example:8388#SS2022",
    "socks5://user:pw@node.example:1080#SOCKS",
    f"vless://{uuid}@node.example:443?security=reality&pbk={pubkey}&sid=0001&fp=chrome&sni=cdn.example#Reality",
    "trojan://pw@node.example:443?sni=cdn.example&type=ws&path=%2Fgame&host=cdn.example#Trojan",
    "anytls://pw@node.example:443?sni=cdn.example#AnyTLS",
    "hy2://pw@node.example:443,4000-4010/?obfs=salamander&obfs-password=secret&hopInterval=10s#HY2",
    "hysteria://node.example:443?auth=pw&upmbps=20&downmbps=100#HY1",
    f"tuic://{uuid}:pw@node.example:443?congestion_control=bbr&udp_relay_mode=native#TUIC",
    "vmess://" + base64.b64encode(json.dumps(dict(v="2", ps="VMess", add="node.example", port="443", id=uuid,
        aid="0", net="grpc", type="none", path="game", tls="tls", sni="cdn.example")).encode()).decode(),
]
body = "\n".join(links).encode()
seen_agent = []


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_):
        pass

    def do_GET(self):
        seen_agent.append(self.headers.get("User-Agent"))
        if self.path == "/redirect":
            self.send_response(302)
            self.send_header("Location", "/base64")
            self.end_headers()
            return
        if self.path == "/unsafe-redirect":
            self.send_response(302)
            self.send_header("Location", "file:///secret")
            self.end_headers()
            return
        if self.path.startswith("/loop"):
            self.send_response(302)
            self.send_header("Location", "/loop")
            self.end_headers()
            return
        payload = body
        code = 200
        if self.path == "/by-agent":
            if self.headers.get("User-Agent") == "Clash.Meta":
                payload = b"proxies:\n  - {name: HY2, type: hysteria2, server: node.example, port: 443, password: fixture}\n"
            else:
                payload = b'{"outbounds":[{"type":"direct","tag":"direct"}]}'
        elif self.path == "/sing-box-only":
            if self.headers.get("User-Agent") == "Clash.Meta":
                code, payload = 406, b"JSON only"
            else:
                payload = b'{"outbounds":[{"type":"direct","tag":"direct"}]}'
        elif self.path == "/base64":
            payload = base64.urlsafe_b64encode(body).rstrip(b"=")
        elif self.path == "/large":
            payload = b"x" * (4 * 1024 * 1024 + 1)
        elif self.path == "/expired":
            code, payload = 403, b"expired token=secret"
        elif self.path == "/html":
            payload = b"<html>expired secret-token</html>"
        self.send_response(code)
        self.send_header("Content-Length", str(len(payload)))
        self.send_header("profile-title", "base64:" + base64.b64encode("测试机场".encode()).decode())
        self.send_header("subscription-userinfo", "upload=12;download=34;total=1024;expire=1704054600")
        self.end_headers()
        try:
            self.wfile.write(payload)
        except (ConnectionError, OSError):
            pass


server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
threading.Thread(target=server.serve_forever, daemon=True).start()


def invoke(request, success=True):
    run = subprocess.run([str(args.worker.resolve())], input=json.dumps(request).encode() + b"\n",
        stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=35)
    result = json.loads(run.stdout)
    assert (run.returncode == 0) == success, result
    assert "secret-token" not in result.get("error", "")
    assert "token=secret" not in result.get("error", "")
    assert not run.stderr, run.stderr.decode(errors="replace")
    return result


try:
    def url(endpoint):
        return f"http://127.0.0.1:{server.server_port}{endpoint}"

    negotiated = invoke({"url": url("/by-agent")})
    assert [node["protocol"] for node in negotiated["nodes"]] == ["hysteria2"]
    fallback = invoke({"url": url("/sing-box-only")})
    assert [node["protocol"] for node in fallback["nodes"]] == ["direct"]
    assert seen_agent[-2:] == ["Clash.Meta", "NetchNative/0.2 sing-box"]
    explicit = invoke({"url": url("/by-agent"), "userAgent": "Netch-Fixture"})
    assert [node["protocol"] for node in explicit["nodes"]] == ["direct"]
    for endpoint in ("/plain", "/base64", "/redirect"):
        result = invoke({"url": f"http://127.0.0.1:{server.server_port}{endpoint}", "userAgent": "Netch-Fixture"})
        assert len(result["nodes"]) == len(links), result
        assert result["metadata"]["title"] == "测试机场"
        assert result["metadata"]["usage"]["total"] == 1024
    for endpoint in ("/large", "/expired", "/html", "/loop", "/unsafe-redirect"):
        invoke({"url": f"http://127.0.0.1:{server.server_port}{endpoint}"}, success=False)
    invoke({"url": "file:///secret"}, success=False)
    invoke({"url": "https://example.com/", "userAgent": "UA\r\nX-Token: secret"}, success=False)
    invoke({"url": f"https://127.0.0.1:{server.server_port}/tls-on-plain-http"}, success=False)
    with tempfile.TemporaryDirectory(prefix="netch-subscription-") as tmp:
        fixture = Path(tmp) / "nodes.txt"
        fixture.write_bytes(body)
        nodes = invoke({"file": str(fixture)})["nodes"]
        def check_nodes(nodes):
            if not args.core:
                return
            for node in nodes:
                config = dict(log=dict(level="warn"), inbounds=[dict(type="socks", tag="game-in", listen="127.0.0.1", listen_port=17890)],
                    outbounds=[node["outbound"]], route=dict(final="proxy", auto_detect_interface=True))
                path = Path(tmp) / "check.json"
                path.write_text(json.dumps(config), encoding="utf-8")
                checked = subprocess.run([str(args.core.resolve()), "check", "-c", str(path)], capture_output=True, timeout=15)
                assert checked.returncode == 0, (node["protocol"], checked.stderr.decode(errors="replace"))
        check_nodes(nodes)
        common = dict(server="node.example", port=443, udp=True, tfo=False, mptcp=False)
        proxies = [
            dict(type="ss", name="ss", cipher="aes-128-gcm", password="pw"),
            dict(type="ss", name="ss2022", cipher="2022-blake3-aes-128-gcm", password="AAECAwQFBgcICQoLDA0ODw=="),
            dict(type="socks5", name="socks", username="user", password="pw"),
            dict(type="vless", name="reality", uuid=uuid, tls=True, **{"reality-opts": {"public-key": pubkey, "short-id": "0001"}, "servername": "cdn.example"}),
            dict(type="vmess", name="vmess", uuid=uuid, tls=True, cipher="auto", network="grpc", **{"grpc-opts": {"grpc-service-name": "game"}}),
            dict(type="trojan", name="trojan", password="pw", network="ws", **{"ws-opts": {"path": "/game", "headers": {"Host": "cdn.example"}}}),
            dict(type="anytls", name="anytls", password="pw"),
            dict(type="tuic", name="tuic", uuid=uuid, password="pw", **{"congestion-controller": "bbr", "udp-relay-mode": "native", "reduce-rtt": True}),
            dict(type="hysteria", name="hy1", up=20, down=100, **{"auth-str": "pw"}),
            dict(type="hysteria2", name="hy2", password="pw", obfs="salamander", ports="443,4000-4010", **{"obfs-password": "secret", "hop-interval": 10}),
        ]
        fixture.write_text("proxies:\n" + "\n".join("  - " + json.dumps(common | p) for p in proxies), encoding="utf-8")
        yaml_nodes = invoke({"file": str(fixture)})["nodes"]
        assert len(yaml_nodes) == len(proxies)
        check_nodes(yaml_nodes)
    assert "Netch-Fixture" in seen_agent
    print(f"PASS: HTTP/Base64/redirect/metadata/errors/size limits/YAML; {len(links)} URI + {len(proxies)} Clash configurations" + (" checked by real sing-box" if args.core else " parsed"))
finally:
    server.shutdown()
    server.server_close()
