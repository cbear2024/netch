"""Run the isolated game scanner without launching a game or changing installations."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument("--worker", required=True, type=Path)
args = parser.parse_args()


def invoke(request, success=True):
    run = subprocess.run([str(args.worker.resolve())], input=json.dumps(request).encode() + b"\n", capture_output=True, timeout=35)
    result = json.loads(run.stdout)
    assert (run.returncode == 0) == success, result
    assert not run.stderr, run.stderr.decode(errors="replace")
    return result


with tempfile.TemporaryDirectory(prefix="netch-game-scan-") as folder:
    exe = Path(folder) / "测试游戏.exe"
    content = bytearray(68)
    content[:2] = b"MZ"
    content[60] = 64
    content[64:] = b"PE\0\0"
    exe.write_bytes(content)
    result = invoke(dict(action="add", executable=str(exe), name="My Game"))
    assert result["game"]["name"] == "My Game"
    assert result["game"]["customName"] == "My Game"
    assert result["game"]["manual"] and result["game"]["available"]
    assert Path(result["game"]["executable"]) == exe
    invoke(dict(action="add", executable=str(exe.with_name("missing.exe"))), success=False)
    fake = exe.with_name("fake.exe")
    fake.write_text("not executable")
    invoke(dict(action="add", executable=str(fake)), success=False)
    invoke(dict(action="unknown"), success=False)
    scan = invoke(dict(action="scan", existing=[dict(id="present", executable=str(exe)), dict(id="absent", executable=str(exe.with_name("missing.exe")))]))
    assert isinstance(scan["games"], list)
    assert scan["availability"] == dict(present=True, absent=False)
    assert exe.read_bytes() == content
    sources = {}
    for game in scan["games"]:
        assert game["id"] and game["name"] and game["installDir"]
        sources[game["source"]] = sources.get(game["source"], 0) + 1
    print("PASS: isolated scanner/manual PE validation/existing paths/no installation writes; discovered", len(scan["games"]), "local installation records", sources)
