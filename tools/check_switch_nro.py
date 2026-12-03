"""Check the Switch hello-world NRO builds, has a valid header, and is deterministic."""
import hashlib
import os
import subprocess
import sys
import tempfile
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
BUILD_SCRIPT = TOOLS / "build_switch.py"
NRO_MAGIC_OFFSET = 0x10
NRO_MAGIC = b"NRO0"
MISSING_CONTEXT = "none"


def build_into(directory, environment=None):
    return subprocess.run([sys.executable, str(BUILD_SCRIPT), "--output", str(directory)],
                          capture_output=True, text=True, env=environment)


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def check_unreachable_docker(root):
    target = root / "unreachable"
    environment = dict(os.environ, SIMS2_DOCKER_CONTEXT=MISSING_CONTEXT)
    result = build_into(target, environment)
    assert result.returncode != 0, "build should fail with unusable Docker context"
    assert not target.exists(), "output directory created before Docker validation"


def check_header(nro):
    assert nro.is_file(), "missing " + str(nro)
    magic = nro.read_bytes()[NRO_MAGIC_OFFSET:NRO_MAGIC_OFFSET + len(NRO_MAGIC)]
    assert magic == NRO_MAGIC, "bad NRO magic %r" % magic


def check_determinism(root):
    hashes = []
    for name in ("first", "second"):
        result = build_into(root / name)
        assert result.returncode == 0, "build %s failed:\n%s%s" % (name, result.stdout, result.stderr)
        nro = root / name / "sims2.nro"
        check_header(nro)
        hashes.append(sha256(nro))
        print("%s sha256 %s" % (name, hashes[-1]))
    assert hashes[0] == hashes[1], "builds differ: %s vs %s" % tuple(hashes)


def main():
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary)
        check_unreachable_docker(root)
        check_determinism(root)
    print("switch nro OK")


if __name__ == "__main__":
    main()
